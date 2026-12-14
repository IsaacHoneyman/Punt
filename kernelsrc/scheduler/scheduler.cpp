#include "scheduler/scheduler.hpp"
#include "cpu/fpu.hpp"
#include "cpu/gdt.hpp"
#include "drivers/pic.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "scheduler/task.hpp"
#include "cpu/x86.hpp"
#include "kernel/panic.hpp"
#include "system_call_codes.h"
#include "user/system_call.hpp"
#include "user/user.hpp"

namespace {

constexpr u64 SLICE = 10; // 10 ms before preempt

Task* current{nullptr}, *idle{nullptr};
u64 nextId{1}; // 0 is kmain
u64 nextSlot{0};
u64 slice{SLICE};

u64 getSlotBase(u64 slot) { return STACK_START + slot * STACK_SLOT + (STACK_SLOT - STACK_SIZE); }

// Runs with interrupts off
void onTick(u64 tick) {
    bool woke{false};
    for (Task* t = current->next; t != current; t = t->next) {
        if (t->state == Task::State::Sleeping && t->wakeTick <= tick) {
            t->state = Task::State::Ready;
            woke = true;
        }
    }

    if (woke && current == idle) { slice = SLICE; Scheduler::yield(); return; }
    if (--slice == 0) { slice = SLICE; Scheduler::yield(); }
}

void idleTask() {
    for (;;) asm volatile("sti; hlt");
}

} // namesapce

void Scheduler::init() {
    current = new Task(); // set up kmain as a task
    current->state = Task::State::Running;
    current->next = current;
    idle = Scheduler::spawn(idleTask);
    PIntervalTimer::setTickHook(onTick);
}

Task* Scheduler::spawn(Task::Fn *fn) {
    u64 id, slot;
    {
        InterruptGuard g;
        id = nextId++; 
        slot = nextSlot++;
    }

    Task* t = new Task(id, fn, getSlotBase(slot));
    if (!t->isValid()) { delete t; return nullptr; } 

    {
        InterruptGuard g;
        t->next = current->next;
        current->next = t;
    }
    
    return t;
}

Task* Scheduler::spawnUser(AddressSpace *space, u64 entry, u64 initialRsp, bool waited) {
    u64 id, slot;
    {
        InterruptGuard g;
        id = nextId++;
        slot = nextSlot++;
    }

    Task* t = new Task(id, User::startTask, getSlotBase(slot));
    t->space = space;
    t->userEntry = entry;
    t->userInitialRsp = initialRsp; 
    t->waited = waited;

    if (!t->isValid()) { delete t; return nullptr; }

    {
        InterruptGuard g;
        t->next = current->next;
        current->next = t;
    }

    return t;
}

void Scheduler::yield() {
    InterruptGuard g;
    Task* before = current;
    Task* next = current->next;
    while (next != current && (next->state != Task::State::Ready || next == idle)) {
        if (next->state == Task::State::Finished) {
            before->next = next->next; 
            delete next;               
            next = before->next;  
            continue;
        }
        before = next;
        next = next->next;
    }
    if (next == current) {
        if (current->state == Task::State::Running) return; // nothing else ready
        next = idle; // No one is ready go idle
    }
    slice = SLICE;

    Task* prev = current;
    if (prev->state == Task::State::Running) prev->state = Task::State::Ready;
    next->state = Task::State::Running;
    current = next;

    if (current->space) {
        GlobalDescriptorTable::setUserEntryStack(current->stack.top()); // stack switch to in kernel mode
        SystemCall::setKernelStack(current->stack.top());
    }
    u64 toSpace = current->space ? current->space->getRootPhysical() : Paging::getKernelRootPhysical();
    if (toSpace != Paging::getCurrentRootPhysical()) Paging::setCurrentRootPhysical(toSpace);
    if (prev->space) FloatingPointUnit::save(prev->fpuState);
    if (current->space) FloatingPointUnit::restore(current->fpuState);
    switchTo(&prev->rsp, current->rsp);
}

Task* Scheduler::getCurrent() { return current; }
  
void Scheduler::sleep(u64 ms) {
    u64 now = PIntervalTimer::getTick();
    sleepUntil(now + ms);
}

void Scheduler::sleepUntil(u64 tick) {
    u64 now = PIntervalTimer::getTick();
    if (tick <= now) return;
    InterruptGuard g;
    current->wakeTick = tick;
    current->state = Task::State::Sleeping;
    yield();
}

i64 Scheduler::wait(u64 id) {
    for (;;) {
        {
        InterruptGuard g;
        bool found{false};
        for (Task* t = current->next; t != current; t = t->next) {
            if (t->id == id) {
                if (t->state == Task::State::Zombie) {
                    t->state = Task::State::Finished; // so can be freeded
                    return t->exitCode;
                }
                found = true;
                break;
            }
        }

        if (!found) return PuntMissingPid;

        }
        sleep(10); // try again later
    }
}

void Scheduler::exit(i64 code) {
    current->exitCode = code;
    current->state = current->waited ? Task::State::Zombie : Task::State::Finished;
    yield();
    Panic::panic("exit: resumed a finished task");
}

Scheduler::Stats Scheduler::getSchedulerInfo() {
    Stats s{};
    Task* cur = current;
    do {
        ++s.taskCount;
        if (cur->state == Task::State::Running) ++s.runningCount;
        else if (cur->state == Task::State::Ready) ++s.readyCount;
        else if (cur->state == Task::State::Sleeping) ++s.sleepingCount;
        else if (cur->state == Task::State::Zombie) ++s.zombieCount;
        else ++s.finishedCount;
        cur = cur->next;
    }
    while (cur != current);
    return s;
}