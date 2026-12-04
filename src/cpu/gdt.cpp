#include "cpu/gdt.hpp"
#include "lib/types.hpp"

namespace {

constinit SegmentDescriptor GDTEntries[7] = {
    0x0000000000000000, // null
    0x00AF9A000000FFFF, // kernel code
    0x00CF92000000FFFF, // kernel data
    0x00CFF2000000FFFF, // user data
    0x00AFFA000000FFFF, // user code
};

struct [[gnu::packed]] GDTRegister {
    u16 limit;
    u64 base;
}; 

struct [[gnu::packed]] TaskStateSegment { // Separate stack for specific interrupts and privilege changes
    u32 reserved0;
    u64 rsp0, rsp1, rsp2;
    u64 reserved1;
    u64 ist[7]; // interrupt stack table
    u64 reserved2;
    u16 reserved3;
    u16 iopbOffset;
};

alignas(16) constinit u8 doubleFaultStack[4096 * 4] {};

constinit TaskStateSegment tss{};

} // namespace

void GlobalDescriptorTable::init() {
    GDTRegister gdtr { sizeof(GDTEntries) - 1, reinterpret_cast<u64>(&GDTEntries)};

    size_t limit = sizeof(TaskStateSegment) - 1;
    u64 base = reinterpret_cast<u64>(&tss);

    tss.iopbOffset = limit + 1;
    tss.ist[0] = reinterpret_cast<u64>(doubleFaultStack) + sizeof(doubleFaultStack); // starts at top
    GDTEntries[5] = (limit & 0xFFFF) | ((base & 0xFFFFFF) << 16) | (0x89ul << 40) | (((base >> 24) & 0xFF) << 56) ;
    GDTEntries[6] = base >> 32;

    asm volatile(
        "lgdt %0;"             // load table
        "mov ax, 0x10;"        // kernel data selector
        "mov ds, ax;"
        "mov es, ax;"
        "mov ss, ax;"
        "mov fs, ax;"
        "mov gs, ax;"
        "push 0x08;"           // kernel code selector
        "lea rax, [rip + 1f];" // computes address of label 1
        "push rax;"
        "retfq;"               // pops RIP then CS
        "1:"
        : : "m"(gdtr) : "rax", "memory");

    asm volatile("ltr %0" : : "r"(Selector::TSS) : "memory"); // loads TSS 
}

void GlobalDescriptorTable::setUserEntryStack(u64 top) {
    tss.rsp0 = top;
}