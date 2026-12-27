#include "memory/address_space.hpp"
#include "bytes.h" // IWYU pragma: keep
#include "kernel/panic.hpp"
#include "memory/hhdm.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "memory/shared.hpp"
#include "system_call_codes.h"

AddressSpace::AddressSpace() {
    if (!Paging::isKernelHalfSealed())
        Panic::panic(
            "Address Space: attempted to create before locking kernel");

    if (!(pt4Phys = PhysicalMemory::allocFrame()))
        return;
    pt4Virt = Memory::toVirtual<u64>(pt4Phys);

    memset(pt4Virt, 0, PAGE_SIZE / 2);
    memcpy(pt4Virt + 256, Paging::getKernelRootVirtual() + 256, PAGE_SIZE / 2);
}

AddressSpace::~AddressSpace() {
    if (!valid())
        return;

    if (Paging::getCurrentRootPhysical() == pt4Phys)
        Panic::panic(
            "Address Space: attempted to destruct active address space");

    for (auto& mapping : sharedRegions) {
        if (mapping.region)
            unmapShared(mapping.region->getId());
    }

    for (u64 i{0}; i < displayPages; ++i)
        Paging::unmap(pt4Virt, DISPLAY_START + i * PAGE_SIZE);

    auto freeTable = [](this auto& self, u64* table, int level,
                        int first = 512) -> void {
        if (level == 0) { // leaf page, i.e. actual code
            PhysicalMemory::freeFrame(Memory::toPhysical(table));
            return;
        }

        for (u16 i = 0; i < first; ++i) {
            if ((table[i] & Paging::Present)) {
                self(Memory::toVirtual<u64>(table[i] & ADDRESS_MASK),
                     level - 1);
            }
        }
        PhysicalMemory::freeFrame(Memory::toPhysical(table));
    };

    freeTable(pt4Virt, 4, 256);
}

u64 AddressSpace::usedMemory() const {
    auto countFrames = [](this auto& self, u64* table, int level, int first = 512) -> u64 {
        if (level == 0) return 1;

        u64 frames{1};
        for (int i = 0; i < first; ++i) {
            if (table[i] & Paging::Present)
                frames += self(Memory::toVirtual<u64>(table[i] & ADDRESS_MASK), level - 1);
        }
        return frames;
    };

    return (countFrames(pt4Virt, 4, 256) - displayPages) * PAGE_SIZE;
}

void AddressSpace::setHeapStart(u64 start) {
    if (heapStart != 0)
        return;

    heapStart = start;
    heapEnd = start;
    heapMapped = start;
}

i64 AddressSpace::growHeap(u64 increment) {
    if (heapStart == 0)
        return PuntNoMemory; // no heap
    if (increment == 0)
        return heapEnd; // request for end heap

    u64 limit = heapStart < SHARED_START
                    ? SHARED_START - PAGE_SIZE
                    : USER_STACK_BOTTOM - PAGE_SIZE; // never into shared
    if (heapEnd > limit || increment > limit - heapEnd)
        return PuntNoMemory;
    u64 newEnd = heapEnd + increment;
    while (heapMapped < alignUp(newEnd)) {
        if (!Paging::mapNew(pt4Virt, heapMapped,
                            Paging::UserSupervisor | Paging::ReadWrite |
                                Paging::NoExecute))
            return PuntNoMemory;
        heapMapped += PAGE_SIZE;
    }

    u64 old = heapEnd;
    heapEnd = newEnd;
    return old;
}

i64 AddressSpace::mapDisplay(u64 phys, u64 size) {
    if (displayPages) return PuntAlreadyMapped;

    u64 first = alignDown(phys);
    u64 pages = (alignUp(phys + size) - first) / PAGE_SIZE;
    if (pages * PAGE_SIZE > DISPLAY_SIZE) return PuntNoMemory;

    for (u64 i{0}; i < pages; ++i) {
        if (!Paging::map(pt4Virt, DISPLAY_START + i * PAGE_SIZE, first + i * PAGE_SIZE,
                         Paging::ReadWrite | Paging::UserSupervisor | Paging::NoExecute)) {
            for (u64 j{0}; j < i; ++j)
                Paging::unmap(pt4Virt, DISPLAY_START + j * PAGE_SIZE);
            return PuntNoMemory;
        }
    }

    displayPages = pages;
    return DISPLAY_START + (phys - first);
}

i64 AddressSpace::mapShared(Shared::MemoryObject& region) {
    u64 addr = sharedNext, pc = region.getPageCount();
    if (addr + pc * PAGE_SIZE > DISPLAY_START)
        return PuntNoMemory;
    sharedNext += (pc + 1) * PAGE_SIZE; // extra guard page

    int freeRegion{-1};
    for (usize i{0}; i < SHARED_REGION_CAP; ++i) {
        if (sharedRegions[i].region == &region)
            return PuntAlreadyMapped;
        if (!sharedRegions[i].region && freeRegion == -1)
            freeRegion = i;
    }
    if (freeRegion == -1)
        return PuntTooMany;

    for (usize i{0}; i < pc; ++i) {
        if (!Paging::map(pt4Virt, addr + i * PAGE_SIZE, region.getFrame(i),
                         Paging::ReadWrite | Paging::UserSupervisor |
                             Paging::NoExecute)) {
            for (usize j{0}; j < i; ++j) {
                Paging::unmap(pt4Virt, addr + j * PAGE_SIZE);
            }
            return PuntNoMemory;
        }
    }

    sharedRegions[freeRegion] = {&region, addr};
    return addr;
}

i64 AddressSpace::unmapShared(u64 id) {
    for (usize i{0}; i < SHARED_REGION_CAP; ++i) {
        if (sharedRegions[i].region && sharedRegions[i].region->getId() == id) {
            Shared::MemoryObject*& r = sharedRegions[i].region;
            for (usize j{0}; j < r->getPageCount(); ++j) {
                Paging::unmap(pt4Virt,
                              sharedRegions[i].address + j * PAGE_SIZE);
            }

            Shared::release(r);
            sharedRegions[i] = {nullptr, 0};
            return PuntNoError;
        }
    }
    return PuntBadHandle;
}