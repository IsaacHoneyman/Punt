#include "scheduler.hpp"
#include "memory/memory_layout.hpp"
#include "scheduler/task.hpp"
#include "cpu/x86.hpp"
#include "kernel/panic.hpp"

namespace {

Task* current{nullptr};
u64 nextId{1}; // 0 is kmain
u64 nextSlot{0};

u64 getSlotBase(u64 slot) { return STACK_START + slot * STACK_SLOT + (STACK_SLOT - STACK_SIZE); }

} // namesapce

void Scheduler::init() {
    current = new Task(); // set up kmain as a task
    current->state = Task::State::Running;
    current->next = current;
}

Task* Scheduler::spawn(Task::Fn *fn) {
    u64 id, slot;
    {
        InterruptGuard g;
        id = nextId++; 
        slot = nextSlot++;
    }

    Task* t = new Task(id, fn, getSlotBase(slot));
    if (!t->stack.valid()) { delete t; return nullptr; }

    {
        InterruptGuard g;
        t->next = current->next;
        current->next = t;
    }
    
    return t;
}

void Scheduler::yield() {
    Task* next = current->next;
    while (next != current && next->state != Task::State::Ready) next = next->next;
    if (next == current) {
        if (current->state == Task::State::Running) return;
        Panic::panic("no task to run");
    }
    Task* prev = current;
    if (prev->state == Task::State::Running) prev->state = Task::State::Ready;
    next->state = Task::State::Running;
    current = next;
    switchTo(&prev->rsp, current->rsp);
}

void Scheduler::exit() {
    current->state = Task::State::Finished;
    yield();
    Panic::panic("exit: resumed a finished task");
}