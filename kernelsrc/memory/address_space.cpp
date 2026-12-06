#include "memory/address_space.hpp"
#include "kernel/panic.hpp"
#include "memory/hhdm.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "lib/bytes.hpp"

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