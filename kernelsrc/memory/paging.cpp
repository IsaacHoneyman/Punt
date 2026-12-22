#include "memory/paging.hpp"
#include "boot/limine/limine.h"
#include "cpu/x86.hpp"
#include "drivers/serial.hpp"
#include "kernel/panic.hpp"
#include "memory/hhdm.hpp"
#include "bytes.h" // IWYU pragma: export

#include "memory/memory_layout.hpp"
#include "memory/physical.hpp"

namespace {

bool sealedKernelHalf{false};

u64* traverseTable(u64* table, u16 index, bool create, bool pt4, bool user) {
    if (!(table[index] & Paging::Flag::Present)) { // table or address not present
        if (!create) return nullptr;

        if (sealedKernelHalf && pt4 && index >= 256) Panic::panic("Paging: attempt to edit locked kernel pt4 | index: ", index);

        u64 frame = PhysicalMemory::allocFrame(user); // user tables can't eat the kernel reserve
        if (frame == 0) return nullptr;
        memset(Memory::toVirtual<u64>(frame), 0, PAGE_SIZE); // zero out
        table[index] = frame | Paging::Flag::Present | Paging::Flag::ReadWrite;
        if (user) table[index] |= Paging::Flag::UserSupervisor;
    }
    return Memory::toVirtual<u64>(table[index] & ADDRESS_MASK);
}

[[nodiscard]] bool mapRange(u64* pt4, u64 virt, u64 phys, u64 size, u64 flags) {
    for (u64 off = 0; off < size; off += PAGE_SIZE) 
        if (!Paging::map(pt4, virt + off, phys + off, flags)) return false;

    return true;
}

bool isUser(u64 virt) {
    return (virt < USER_END);
}

extern "C" char 
    requestsStart[], requestsEnd[], 
    textStart[], textEnd[], 
    rodataStart[], rodataEnd[], 
    dataStart[], dataEnd[];

u64 *kernelPt4, kernelPt4Phys;
u64 basePhys, baseVirt;

u64 currentPt4Phys;

} // namespace

void Paging::init(limine_executable_address_response *ea, limine_memmap_response* map) {
    u64 before = PhysicalMemory::getUsedFrames();

    kernelPt4Phys = PhysicalMemory::allocFrame();
    if (kernelPt4Phys == 0) Panic::panic("Paging: no RAM for paging table");
    kernelPt4 = Memory::toVirtual<u64>(kernelPt4Phys);
    memset(kernelPt4, 0, FRAME_SIZE);

    basePhys = ea->physical_base;
    baseVirt = ea->virtual_base;

    auto mapSection = [](char* startSym, char* endSym, u64 flags) {
        u64 start = reinterpret_cast<u64>(startSym);
        u64 size = reinterpret_cast<u64>(endSym) - start; 
        u64 phys = start - baseVirt + basePhys;
        if (!mapRange(kernelPt4, start, phys, size, flags))
            Panic::panic("Paging: out of memory mapping kernel at ", Hex{start, 16});
    };

    mapSection(requestsStart, requestsEnd, ReadWrite | NoExecute);
    mapSection(textStart, textEnd, 0);
    mapSection(rodataStart, rodataEnd, NoExecute);
    mapSection(dataStart, dataEnd, ReadWrite | NoExecute);

    for (usize i = 0; i < map->entry_count; ++i) {
        limine_memmap_entry* e = map->entries[i];
        if (e->type != LIMINE_MEMMAP_USABLE && e->type != LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE && 
            e->type != LIMINE_MEMMAP_EXECUTABLE_AND_MODULES && e->type != LIMINE_MEMMAP_FRAMEBUFFER && 
            e->type != LIMINE_MEMMAP_RESERVED_MAPPED) continue; 
        
        u64 base = alignDown(e->base);
        u64 size = alignUp(e->base + e->length) - base;

        if (!mapRange(kernelPt4, Memory::hhdmOffset + base, base, size, ReadWrite | NoExecute))
            Panic::panic("Paging: out of memory mapping HHDM at ", Hex{base, 16});
    }

    u64 efer = MSR::read(MSR::EFER); // off 63 is reserved
    if (!(efer & (u64{1} << 11))) MSR::write(MSR::EFER, efer | (u64{1} << 11)); // NEX (no-execute enable)

    u64 cr0; // make read only pages read-only for ring 0
    asm volatile("mov %0, cr0" : "=r"(cr0));
    if (!(cr0 & (u64{1} << 16))) 
        asm volatile("mov cr0, %0" :: "r"(cr0 | (u64{1} << 16)));

    // check new tables before enabling them
    auto expectKernel = [](u64 virt, const char* what) {
        if (translate(kernelPt4, virt) != virt - baseVirt + basePhys)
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
    setCurrentRootPhysical(kernelPt4Phys);
    Serial::writeF("Paging: on our own tables\n");

    Serial::writeF("Paging: ", PhysicalMemory::getUsedFrames() - before, " frames for tables\n");
}

[[nodiscard]] bool Paging::map(u64* pt4, u64 virt, u64 phys, u64 flags) {
    InterruptGuard g; // stops interrupts for the duration of the function
    if ((virt | phys) & 0xFFF) Panic::panic("Page map: unaligned ", Hex{virt, 16}, " - ", Hex{phys, 16});
    u64* table = pt4;
    for (usize i{0}; i < 3; ++i) {
        table = traverseTable(table, (virt >> PT_SHIFTS[i]) & 511, true, i == 0, isUser(virt));
        if (table == nullptr) return false;
    }
    u64& e = table[(virt >> PT_SHIFTS[3]) & 511];
    if (e & Flag::Present) Panic::panic("Page map: already mapped ", Hex{virt, 16}, " - ", Hex{phys, 16});
    e = phys | flags | Present; 
    return true;
}

[[nodiscard]] u64 Paging::mapNew(u64 *pt4, u64 virt, u64 flags) {
    u64 frame = PhysicalMemory::allocFrame(flags & UserSupervisor);
    if (frame == 0) return 0;
    memset(Memory::toVirtual(frame), 0, FRAME_SIZE);
    if (!Paging::map(pt4, virt, frame, flags)) {
        PhysicalMemory::freeFrame(frame);
        return 0;
    }
    return frame;
}

// Returns frame on success, 0 on failure
u64 Paging::unmap(u64 *pt4, u64 virt) {
    InterruptGuard g; // stops interrupts for the duration of the function
    if (virt & 0xFFF) Panic::panic("Page unmap: unaligned ", Hex{virt, 16});
    u64* table = pt4;
    for (usize i{0}; i < 3; ++i) {
        table = traverseTable(table, (virt >> PT_SHIFTS[i]) & 511, false, i == 0, isUser(virt));
        if (table == nullptr) return 0;
    }
    u64& e = table[(virt >> PT_SHIFTS[3]) & 511];
    if (!(e & Flag::Present)) return 0;
    u64 frame = e & ADDRESS_MASK;
    e = 0; // clear
    asm volatile("invlpg [%0]" :: "r"(virt) : "memory");
    return frame;
}

// returns frame on success, 0 on failure
u64 Paging::translate(u64 *pt4, u64 virt) {
    u64* table = pt4;
    for (usize i{0}; i < 3; ++i) {
        table = traverseTable(table, (virt >> PT_SHIFTS[i]) & 511, false, i == 0, isUser(virt));
        if (table == nullptr) return 0;
    }
    u64& e = table[(virt >> PT_SHIFTS[3]) & 511];
    if (!(e & Flag::Present)) return 0;
    return (e & ADDRESS_MASK) | (virt & 0xFFF);
}

u64 Paging::flags(u64 *pt4, u64 virt) {
    static constexpr u64 FLAG_AND_MASK = Present | ReadWrite | UserSupervisor; 
    static constexpr u64 FLAG_OR_MASK = NoExecute;
    u64 flags{FLAG_AND_MASK};
    u64* table = pt4;

    for (usize i{0}; i < 4; ++i) {
        u16 index = (virt >> PT_SHIFTS[i] & 511);
        flags &= (table[index] & FLAG_AND_MASK) | FLAG_OR_MASK;
        flags |= (table[index] & FLAG_OR_MASK);
        table = traverseTable(table, index, false, i==0, false);
        if (!table) return 0;
    }
    return flags;
}

void Paging::setCurrentRootPhysical(u64 pt4) {
    InterruptGuard g;
    currentPt4Phys = pt4;
    asm volatile("mov cr3, %0" :: "r"(pt4) : "memory");
}

u64 Paging::getCurrentRootPhysical() { return currentPt4Phys; }
u64* Paging::getCurrentRootVirtual() { return Memory::toVirtual<u64>(currentPt4Phys); }

u64 Paging::getKernelRootPhysical() { return kernelPt4Phys; }
u64* Paging::getKernelRootVirtual() { return kernelPt4; }

void Paging::sealKernelHalf() {
    if (baseVirt != KERNEL_START)
        Panic::panic("Kernel Page Seal: KERNEL_START ", Hex{KERNEL_START, 16}, " != load address ", Hex{baseVirt, 16});

    traverseTable(kernelPt4, (TEST_VIRT >> PT_SHIFTS[0]) & 511, true, true, false); // create virt page if not existing

    #define isPresent(mem, msg) if (!traverseTable(kernelPt4, (mem >> PT_SHIFTS[0]) & 511, false, true, false)) \
        Panic::panic("Kernel Page Seal: ", msg)

    isPresent(TEST_VIRT, "test pt4 is missing");
    isPresent(Memory::hhdmOffset, "hhdm pt4 is missing");
    isPresent(HEAP_START, "heap pt4 entry is missing");
    isPresent(STACK_START, "stack pt4 entry is missing");
    isPresent(KERNEL_START, "kernel pt4 entry is missing");

    Serial::write("Kernel Page Seal: pt4 sealed\n");

    sealedKernelHalf = true; 

    #undef isPresent
}

bool Paging::isKernelHalfSealed() { return sealedKernelHalf; }