#include "user/user.hpp"
#include "cpu/gdt.hpp"
#include "filesystem/initrd.hpp"
#include "memory/address_space.hpp"
#include "memory/memory_layout.hpp"
#include "scheduler/scheduler.hpp"
#include "scheduler/task.hpp"
#include "system_call_codes.h"
#include "user/elf.hpp"

[[noreturn]] void User::startTask() {
    Task* t = Scheduler::getCurrent();
    enterUser(t->userEntry, t->userInitialRsp, Selector::USER_CODE, Selector::USER_DATA); 
}

i64 User::spawn(const char *name, u64 parentPid) {
    const Initrd::File* f = Initrd::find(name);
    if (!f) return PuntNoProgram;
    AddressSpace* space = new AddressSpace;
    if (!space->valid()) { delete space; return PuntNoMemory; }
    u64 entry = Elf::load(f->data, f->size, *space);
    if (!entry) { delete space; return PuntBadProgram; }
    Task* t = Scheduler::spawnUser(space, entry, USER_STACK_TOP, true, parentPid);
    if (!t) return PuntNoMemory; // spawnUser takes care of 
    return t->id;
}