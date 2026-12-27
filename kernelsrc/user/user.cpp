#include "user/user.hpp"
#include "bytes.h" // IWYU pragma: keep
#include "cpu/gdt.hpp"
#include "filesystem/initrd.hpp"
#include "lib/string.hpp"
#include "memory/address_space.hpp"
#include "memory/hhdm.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "scheduler/scheduler.hpp"
#include "scheduler/task.hpp"
#include "system_call_codes.h"
#include "user/elf.hpp"
#include "lib/util.hpp"

[[noreturn]] void User::startTask() {
    Task* t = Scheduler::getCurrent();
    enterUser(t->userEntry, t->userInitialRsp, Selector::USER_CODE, Selector::USER_DATA); 
}

i64 User::spawn(const char *line, u64 parentPid) {
    char name[101];
    usize nameLen = String::findFirst(line) - line;
    if (nameLen >= sizeof(name)) return PuntNoProgram;
    memcpy(name, line, nameLen);
    name[nameLen] = '\0';

    const Initrd::File* f = Initrd::find(name);
    if (!f) return PuntNoProgram;
    AddressSpace* space = new AddressSpace;
    if (!space->valid()) { delete space; return PuntNoMemory; }
    u64 entry = Elf::load(f->data, f->size, *space);
    if (!entry) { delete space; return PuntBadProgram; }
    // convert from child address space to ours
    u64* virt = static_cast<u64*>(Memory::toVirtual(Paging::translate(space->getRootVirtual(), USER_STACK_TOP - 256)));
    memcpy(virt, line, String::len(line) + 1);
    Task* t = Scheduler::spawnUser(space, entry, USER_STACK_TOP - 256, true, parentPid);
    if (!t) return PuntNoMemory; // spawnUser takes care of 
    t->name[min(nameLen, 31ul)] = '\0';
    memcpy(t->name, name, min(nameLen, 31ul));
    return t->id;
}