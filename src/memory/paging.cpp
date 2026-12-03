#include "memory/paging.hpp"
#include "boot/limine.h"
#include "cpu/x86.hpp"
#include "drivers/serial.hpp"
#include "kernel/panic.hpp"
#include "memory/hhdm.hpp"
#include "lib/mem.hpp"
#include "memory/memory_layout.hpp"
#include "memory/physical.hpp"

namespace {

constexpr u64 ADDRESS_MASK = ((u64{1} << 40) - 1) << 12;
constexpr u64 PT_SHIFTS[3] = {39, 30, 21};

u64* traverseTable(u64* table, u16 index, bool create) {
    if (!(table[index] & Paging::Flag::PRESENT)) { // table or address not present
        if (!create) return nullptr;
        u64 frame = PhysicalMemory::allocFrame();
        if (frame == 0) return nullptr;
        memset(Memory::toVirtual<u64>(frame), 0, PAGE_SIZE); // zero out
        table[index] = frame | Paging::Flag::PRESENT | Paging::Flag::READ_WRITE;
    }
    return Memory::toVirtual<u64>(table[index] & ADDRESS_MASK);
}

[[nodiscard]] bool mapRange(u64* pt4, u64 virt, u64 phys, u64 size, u64 flags) {
    for (u64 off = 0; off < size; off += PAGE_SIZE) 
        if (!Paging::map(pt4, virt + off, phys + off, flags)) return false;

    return true;
}

extern "C" char 
    requestsStart[], requestsEnd[], 
    textStart[], textEnd[], 
    rodataStart[], rodataEnd[], 
    dataStart[], dataEnd[];

u64 *kernelPt4, kernelPt4Phys;
u64 physicalBase, virtualBase;

} // namespace

void Paging::init(limine_executable_address_response *ea, limine_memmap_response* map) {
    u64 before = PhysicalMemory::getUsedFrames();

    kernelPt4Phys = PhysicalMemory::allocFrame();
    if (kernelPt4Phys == 0) Panic::panic("Paging: no RAM for paging table");
    kernelPt4 = Memory::toVirtual<u64>(kernelPt4Phys);
    memset(kernelPt4, 0, FRAME_SIZE);

    physicalBase = ea->physical_base;
    virtualBase = ea->virtual_base;

    auto mapSection = [](char* startSym, char* endSym, u64 flags) {
        u64 start = reinterpret_cast<u64>(startSym);
        u64 size = reinterpret_cast<u64>(endSym) - start; 
        u64 phys = start - virtualBase + physicalBase;
        if (!mapRange(kernelPt4, start, phys, size, flags))
            Panic::panic("Paging: out of memory mapping kernel at ", Hex{start, 16});
    };

    mapSection(requestsStart, requestsEnd, READ_WRITE | NO_EXECUTE);
    mapSection(textStart, textEnd, 0);
    mapSection(rodataStart, rodataEnd, NO_EXECUTE);
    mapSection(dataStart, dataEnd, READ_WRITE | NO_EXECUTE);

    for (size_t i = 0; i < map->entry_count; ++i) {
        limine_memmap_entry* e = map->entries[i];
        if (e->type != LIMINE_MEMMAP_USABLE && e->type != LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE && 
            e->type != LIMINE_MEMMAP_EXECUTABLE_AND_MODULES && e->type != LIMINE_MEMMAP_FRAMEBUFFER && 
            e->type != LIMINE_MEMMAP_RESERVED_MAPPED) continue; 
        
        u64 base = alignDown(e->base);
        u64 size = alignUp(e->base + e->length) - base;

        if (!mapRange(kernelPt4, Memory::hhdmOffset + base, base, size, READ_WRITE | NO_EXECUTE))
            Panic::panic("Paging: out of memory mapping HHDM at ", Hex{base, 16});
    }

    constexpr u32 EFER = 0xC0000080;
    u64 efer = readMsr(EFER); // off 63 is reserved
    if (!(efer & (u64{1} << 11))) writeMsr(EFER, efer | (u64{1} << 11)); // NEX (no-execute enable)

    u64 cr0; // make read only pages read-only for ring 0
    asm volatile("mov %0, cr0" : "=r"(cr0));
    if (!(cr0 & (u64{1} << 16))) 
        asm volatile("mov cr0, %0" :: "r"(cr0 | (u64{1} << 16)));

    // check new tables before enabling them
    auto expectKernel = [](u64 virt, const char* what) {
        if (translate(kernelPt4, virt) != virt - virtualBase + physicalBase)
            Panic::panic("Paging: ", what, " mapped wrong at ", Hex{virt, 16});
    };

    expectKernel(reinterpret_cast<u64>(textStart), ".text");
    expectKernel(reinterpret_cast<u64>(&kernelPt4), ".bss");

    u64 rsp;
    asm volatile("mov %0, rsp" : "=r"(rsp));                          
    if (translate(kernelPt4, rsp) == 0) Panic::panic("Paging: stack not mapped");

    if (translate(kernelPt4, Memory::hhdmOffset + kernelPt4Phys) != kernelPt4Phys)
        Panic::panic("Paging: HHDM mapped wrong");                     

    // Switch: CR3 takes the physical address of the top table.
    asm volatile("mov cr3, %0" :: "r"(kernelPt4Phys) : "memory");
    Serial::writeF("Paging: on our own tables\n");

    Serial::writeF("Paging: ", PhysicalMemory::getUsedFrames() - before, " frames for tables\n");
}

[[nodiscard]] bool Paging::map(u64* pt4, u64 virt, u64 phys, u64 flags) {
    InterruptGuard g; // stops interrupts for the duration of the function
    if ((virt | phys) & 0xFFF) Panic::panic("Page map: unaligned ", Hex{virt, 16}, " - ", Hex{phys, 16});
    u64* table = pt4;
    for (size_t i{0}; i < 3; ++i) {
        table = traverseTable(table, (virt >> PT_SHIFTS[i]) & 511, true);
        if (table == nullptr) return false;
    }
    u64& e = table[(virt >> 12) & 511];
    if (e & Flag::PRESENT) Panic::panic("Page map: already mapped ", Hex{virt, 16}, " - ", Hex{phys, 16});
    e = phys | flags | PRESENT; 
    return true;
}

// Returns frame on success, 0 on failure
u64 Paging::unmap(u64 *pt4, u64 virt) {
    InterruptGuard g; // stops interrupts for the duration of the function
    if (virt & 0xFFF) Panic::panic("Page unmap: unaligned ", Hex{virt, 16});
    u64* table = pt4;
    for (size_t i{0}; i < 3; ++i) {
        table = traverseTable(table, (virt >> PT_SHIFTS[i]) & 511, false);
        if (table == nullptr) return 0;
    }
    u64& e = table[(virt >> 12) & 511];
    if (!(e & Flag::PRESENT)) return 0;
    u64 frame = e & ADDRESS_MASK;
    e = 0; // clear
    asm volatile("invlpg [%0]" :: "r"(virt) : "memory");
    return frame;
}

// returns frame on success, 0 on failure
u64 Paging::translate(u64 *pt4, u64 virt) {
    u64* table = pt4;
    for (size_t i{0}; i < 3; ++i) {
        table = traverseTable(table, (virt >> PT_SHIFTS[i]) & 511, false);
        if (table == nullptr) return 0;
    }
    u64& e = table[(virt >> 12) & 511];
    if (!(e & Flag::PRESENT)) return 0;
    return (e & ADDRESS_MASK) | (virt & 0xFFF);
}

u64* Paging::getKernelPt4() { return kernelPt4; }