#include "scheduler/task.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "scheduler/scheduler.hpp"

Task::Task(u64 id, Fn* entry, u64 stackBase) : 
id{id}, stack{Paging::getKernelRootVirtual(), stackBase, STACK_SIZE, Paging::ReadWrite | Paging::NoExecute}, space{} {
    FloatingPointUnit::reset(fpuState);
    if (!isValid()) return; // nullptr space is okay i.e. root
    u64* sp = reinterpret_cast<u64*>(stack.top());
    *--sp = reinterpret_cast<u64>(&taskTrampoline); // top - 8
    *--sp = reinterpret_cast<u64>(entry); // top - 16, rbx
    for (usize i = 0; i < 5; ++i) *--sp = 0; // rbp, r12-15
    rsp = reinterpret_cast<u64>(sp); // top - 56
}

Task::~Task() {
    delete space;
}

extern "C" [[noreturn]] void taskExit() { Scheduler::exit(); }
