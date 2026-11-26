#include "cpu/gdt.hpp"

namespace {

constinit SegmentDescriptor GDTEntries[5] = {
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

} // namespace

void GlobalDescriptorTable::init() {
    GDTRegister gdtr { sizeof(GDTEntries) - 1, reinterpret_cast<u64>(&GDTEntries)};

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
}