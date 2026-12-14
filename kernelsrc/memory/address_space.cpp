#include "memory/address_space.hpp"
#include "kernel/panic.hpp"
#include "memory/hhdm.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "bytes.h" // IWYU pragma: keep
#include "system_call_codes.h"

AddressSpace::AddressSpace() {
    if (!Paging::isKernelHalfSealed())
        Panic::panic("Address Space: attempted to create before locking kernel");

    if (!(pt4Phys = PhysicalMemory::allocFrame())) return;
    pt4Virt = Memory::toVirtual<u64>(pt4Phys);

    memset(pt4Virt, 0, PAGE_SIZE / 2);
    memcpy(pt4Virt + 256, Paging::getKernelRootVirtual() + 256, PAGE_SIZE / 2);
}

AddressSpace::~AddressSpace() {
    if (!valid()) return;

    if (Paging::getCurrentRootPhysical() == pt4Phys)
        Panic::panic("Address Space: attempted to destruct active address space");

    auto freeTable = [](this auto& self, u64* table, int level, int first = 512) -> void {
        if (level == 0) {  // leaf page, i.e. actual code 
            PhysicalMemory::freeFrame(Memory::toPhysical(table));
            return;
        }

        for (u16 i = 0; i < first; ++i) {
            if ((table[i] & Paging::Present)) {
                self(Memory::toVirtual<u64>(table[i] & ADDRESS_MASK), level - 1);
            }
        }
        PhysicalMemory::freeFrame(Memory::toPhysical(table));
    };

    freeTable(pt4Virt, 4, 256);
}

void AddressSpace::setHeapStart(u64 start) {
    if (heapStart != 0) return;

    heapStart = start;
    heapEnd = start;
    heapMapped = start;
}

i64 AddressSpace::growHeap(u64 increment) {
    if (heapStart == 0) return PuntNoMemory; // no heap
    if (increment == 0) return heapEnd; // request for end heap

    if (increment > USER_STACK_BOTTOM - PAGE_SIZE - heapEnd) return PuntNoMemory;
    u64 newEnd = heapEnd + increment;
    while (heapMapped < alignUp(newEnd)) {
        if (!Paging::mapNew(pt4Virt, heapMapped, Paging::UserSupervisor | Paging::ReadWrite | Paging::NoExecute))
            return PuntNoMemory;
        heapMapped += PAGE_SIZE;
    }

    u64 old = heapEnd;
    heapEnd = newEnd;
    return old;
}