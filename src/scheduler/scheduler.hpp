#pragma once
#include "lib/types.hpp"
#include "scheduler/task.hpp"

namespace Scheduler {

void init();
Task* spawn(Task::Fn* fn);
void yield();
[[noreturn]] void exit();

} // Scheduler