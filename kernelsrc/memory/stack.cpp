#include "memory/stack.hpp"
#include "kernel/panic.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"

Stack::Stack(u64* rootVirtual, u64 base, u64 size, u64 flags) {
    if (base % PAGE_SIZE) Panic::panic("Stack: base unaligned ", Hex{base, 16});
    if (size == 0 || size % PAGE_SIZE) Panic::panic("Stack: size unaligned ", Hex{size, 16});

    bool success{true};
    for (u64 i = base; i < base + size; i += PAGE_SIZE) {
        u64 frame = PhysicalMemory::allocFrame();
        if (frame == 0) { success = false; break; }
        if (!Paging::map(rootVirtual, i, frame, flags)) { success = false; PhysicalMemory::freeFrame(frame); break; }
    }

    if (!success) {
        for (u64 i = base; i < base + size; i += PAGE_SIZE) {
            if (Paging::translate(rootVirtual, i)) { // page was mapped
                PhysicalMemory::freeFrame(Paging::unmap(rootVirtual, i));
            }
        }
        // set to non-valid state
        this->pt4 = nullptr;
        this->base = 0;
        this->size = 0;
        return;
    }

    this->pt4 = rootVirtual;
    this->base = base;
    this->size = size;
} 

Stack::~Stack() {
    if (!valid()) return;
    for (u64 i = base; i < base + size; i += PAGE_SIZE) {
        PhysicalMemory::freeFrame(Paging::unmap(pt4, i));
    }
}