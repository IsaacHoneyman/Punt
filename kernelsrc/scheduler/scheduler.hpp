#pragma once
#include "lib/types.hpp"
#include "memory/address_space.hpp"
#include "scheduler/task.hpp"

namespace Scheduler {

void init();
Task* spawn(Task::Fn* fn);
Task* spawnUser(AddressSpace* space, u64 entry, u64 initialRsp);
Task* getCurrent();

void yield();
void sleep(u64 ms);
void sleepUntil(u64 tick);

[[noreturn]] void exit();

struct Stats {
    u64 taskCount;
    u64 runningCount;
    u64 readyCount;
    u64 sleepingCount;
    u64 finishedCount;
};

Stats getSchedulerInfo();

} // Scheduler