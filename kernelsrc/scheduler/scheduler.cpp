#include "scheduler/scheduler.hpp"
#include "cpu/fpu.hpp"
#include "cpu/gdt.hpp"
#include "drivers/frame_buffer.hpp"
#include "drivers/pic.hpp"
#include "inter_process.h"
#include "interprocess/inter_process.hpp"
#include "kernel/console/kernel_console.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "scheduler/task.hpp"
#include "cpu/x86.hpp"
#include "kernel/panic.hpp"
#include "system_call_codes.h"
#include "user/system_call.hpp"
#include "user/user.hpp"
#include "bytes.h" // IWYU pragma: export

namespace {

constexpr u64 SLICE = 10; // 10 ms before preempt

Task* current{nullptr}, *idle{nullptr};
u64 nextId{1}; // 0 is kmain
u64 nextSlot{0};
u64 slice{SLICE};

u64 getSlotBase(u64 slot) { return STACK_START + slot * STACK_SLOT + (STACK_SLOT - STACK_SIZE); }

// Runs with interrupts off
void onTick(u64 tick) {
    ++current->cpuTicks;
    bool woke{false};
    for (Task* t = current->next; t != current; t = t->next) {
        if ((t->state == Task::State::Blocked || t->state == Task::State::Sleeping) && t->wakeTick <= tick) {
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
    memcpy(current->name, "kmain", sizeof("kmain"));
    current->state = Task::State::Running;
    current->next = current;
    idle = Scheduler::spawn(idleTask);
    memcpy(idle->name, "idle", sizeof("idle"));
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

Task* Scheduler::spawnUser(AddressSpace *space, u64 entry, u64 initialRsp, bool waited, u64 parentId) {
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
    t->parentId = parentId;

    if (!t->isValid()) { delete t; return nullptr; }
    {
        InterruptGuard g;
        t->next = current->next;
        current->next = t;
    }

    return t;
}

Task* Scheduler::find(u64 id) { // caller requires IG, hoare logic
    InterruptGuard g;
    Task* cur{current};
    do {
        if (cur->id == id) {
            if (cur->state == Task::State::Zombie || cur->state == Task::State::Finished)
                return nullptr; // task is done
            return cur;
        }
        cur = cur->next;
    }
    while (cur != current);

    return nullptr; // missing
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
    sleepUntil((ms > PUNT_FOREVER - now) ? PUNT_FOREVER : now + ms);
}

void Scheduler::sleepUntil(u64 tick) {
    u64 now = PIntervalTimer::getTick();
    if (tick <= now) return;
    InterruptGuard g;
    if (current->killed) return;
    current->wakeTick = tick;
    current->state = Task::State::Sleeping;
    yield();
}

void Scheduler::block(u64 tick) {
    InterruptGuard g;
    if (current->killed) return;
    current->wakeTick = tick;
    current->state = Task::State::Blocked;
    yield();
}

bool Scheduler::unblock(Task *task) { // caller requires IG. hoare logic
    if (task->state == Task::State::Blocked) {
        task->state = Task::State::Ready;
        return true;
    }
    return false;
}

i64 Scheduler::wait(u64 id, u64 parentId, i64& code) {
    for (;;) {
        InterruptGuard g;
        if (current->killed) return PuntKilled;
        bool found{false};
        for (Task* t = current->next; t != current; t = t->next) {
            if (t->id == id && t->parentId == parentId) {
                if (t->state == Task::State::Zombie) {
                    t->state = Task::State::Finished; // so can be freeded
                    code = t->exitCode;
                    return PuntNoError;
                }
                found = t->state != Task::State::Finished;
                break;
            }
        }

        if (!found) return PuntMissingPid;

        Scheduler::block(PUNT_FOREVER); // block until the child is a zombie
    }
}

i64 Scheduler::kill(u64 id, u64 parentId) {
    InterruptGuard g;
    Task* t = find(id);
    if (!t || t->parentId != parentId) return PuntMissingPid;
    t->killed = true;
    if (t->state == Task::State::Blocked || t->state == Task::State::Sleeping) 
        t->state = Task::State::Ready; // scheduler will then kill it

    return PuntNoError;
}

void Scheduler::exit(i64 code) {
    InterruptGuard g;
    PuntMessage msg{.senderPid = 0, .type = PuntChildExited, .data = {current->id, (u64)code} };

    u64 owner = FrameBuffer::get().getOwnerPid();
    if (owner && owner != current->parentId) InterProcess::send(FrameBuffer::get().getOwnerPid(), msg);
    if (current->parentId) InterProcess::send(current->parentId, msg);

    for (Task* t = current->next; t != current; t = t->next) {
        if (t->parentId == current->id) {
            if (t->state == Task::State::Zombie) t->state = Task::State::Finished;
            else t->waited = false;
            
            t->parentId = 0; // also kernel
        }
    }

    if (Task* parent = find(current->parentId)) unblock(parent);

    if (current->space && current->space->isDisplayOwner()) {
        FrameBuffer::get().freeClaim();
        KernelConsole::clear(); // bring us back to kernel, so system can be recovered
    }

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
        else if (cur->state == Task::State::Blocked) ++s.blockedCount;
        else if (cur->state == Task::State::Zombie) ++s.zombieCount;
        else ++s.finishedCount;
        cur = cur->next;
    }
    while (cur != current);
    return s;
}