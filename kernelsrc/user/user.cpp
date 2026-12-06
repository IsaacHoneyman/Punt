#include "user/user.hpp"
#include "cpu/gdt.hpp"
#include "scheduler/scheduler.hpp"
#include "scheduler/task.hpp"

[[noreturn]] void User::startTask() {
    Task* t = Scheduler::getCurrent();
    enterUser(t->userEntry, t->userInitialRsp, Selector::USER_CODE, Selector::USER_DATA); 
}