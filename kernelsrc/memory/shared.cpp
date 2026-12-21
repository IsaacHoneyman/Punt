#include "memory/shared.hpp"
#include "cpu/x86.hpp"
#include "memory/heap.hpp"
#include "memory/hhdm.hpp"
#include "memory/memory_layout.hpp"
#include "memory/physical.hpp"
#include "memory/address_space.hpp"
#include "scheduler/scheduler.hpp"
#include "scheduler/task.hpp"
#include "bytes.h" // IWYU pragma: keep
#include "system_call_codes.h"

namespace {

Shared::MemoryObject* shared[SHARED_REGION_CAP]; // max of 64 (arbitry, can be upped)

} // namespace

Shared::MemoryObject::MemoryObject(u64 size) {
    static u64 CURRENT_ID = 1;

    if (u64 dpc; (dpc = alignUp(size) / PAGE_SIZE ) > UINT16_MAX || dpc == 0) return;
    else pageCount = dpc;
    frames = static_cast<u64*>(Heap::alloc(pageCount * sizeof(u64))); // prevent panic in user space
    if (!frames) return; // alloc failed

    for (usize i{0}; i < pageCount; ++i) {
        if (!(frames[i] = PhysicalMemory::allocFrame(true))) {
            for (usize j{0}; j < i; ++j) {
                PhysicalMemory::freeFrame(frames[j]); // cleanup
            }
            Heap::free(frames);
            return;
        }
        memset(Memory::toVirtual(frames[i]), 0, PAGE_SIZE);
    }

    InterruptGuard g; // ids must remain unique
    id = CURRENT_ID++;
}

Shared::MemoryObject::~MemoryObject() {
    if (!isValid()) return;

    for (usize i{0}; i < pageCount; ++i) PhysicalMemory::freeFrame(frames[i]);
    Heap::free(frames);
}

// --- General functions ---

Shared::MemoryObject* Shared::find(u64 id) {
    for (usize i{0}; i < SHARED_REGION_CAP; ++i) {
        if (shared[i] && shared[i]->getId() == id) return shared[i];
    }
    return nullptr;
}

i64 Shared::create(u64 size, AddressSpace& space, u64& address) {
    void* memory = Heap::alloc(sizeof(MemoryObject));
    if (!memory) return PuntNoMemory;
    MemoryObject* region = new (memory) MemoryObject(size);
    if (!region->isValid()) { Heap::free(memory); return PuntNoMemory; };
    i64 result = space.mapShared(*region);
    if (result < 0) { // error
        region->~MemoryObject();
        Heap::free(region);
        return result;
    }
    region->aquire();
    region->allowed[0] = Scheduler::getCurrent()->id;

    {
        InterruptGuard g;
        for (usize i{0}; i < SHARED_REGION_CAP; ++i) {
            if (!shared[i]) {
                shared[i] = region;
                address = static_cast<u64>(result);
                return region->id;
            }
        }
    }

    space.unmapShared(region->id); // table full: drops the only reference, which frees it
    return PuntTooMany;
}

i64 Shared::map(u64 id, AddressSpace &space) {
    InterruptGuard g;
    MemoryObject* region = Shared::find(id);
    if (!region || !region->mayMap(Scheduler::getCurrent()->id)) return PuntBadHandle; // same error: ids stay secret
    i64 result = space.mapShared(*region);
    if (result < 0) return result;
    region->aquire();
    return result;
}

i64 Shared::grant(u64 id, u64 pid) {
    InterruptGuard g;
    MemoryObject* region = Shared::find(id);
    if (!region || region->allowed[0] != Scheduler::getCurrent()->id) return PuntBadHandle;
    for (u64& p : region->allowed) if (p == pid || (p == 0 && pid != region->allowed[0])) { p = pid; return PuntNoError; }
    return region->mayMap(pid) ? PuntNoError : PuntTooMany;
}

void Shared::release(MemoryObject *region) {
    if (!region) return;
    InterruptGuard g;
    if (region->release()) {
        for (usize i{0}; i < SHARED_REGION_CAP; ++i) {
            if (shared[i] && shared[i]->getId() == region->getId()) shared[i] = nullptr;
        }

        region->~MemoryObject();
        Heap::free(region);
    }
}