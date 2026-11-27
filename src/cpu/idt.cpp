#include "cpu/idt.hpp"
#include "cpu/gdt.hpp"
#include "drivers/keyboard.hpp"
#include "drivers/pic.hpp"
#include "drivers/serial.hpp"
#include "cpu/x86.hpp"

namespace {

struct [[gnu::packed]] IDTEntry {
    u16 offsetLow, selector;
    u8 ist, typeAttr;
    u16 offsetMid;
    u32 offsetHigh, reserved;

    IDTEntry() = default;
    explicit IDTEntry(u64 handler, u8 ist = 0) {
        offsetLow = handler & 0xFFFF;
        offsetMid = (handler >> 16) & 0xFFFF;
        offsetHigh = handler >> 32;
        selector = Selector::KERNEL_CODE;
        typeAttr = 0x8E; // present, ring 0, 64 bit
        this->ist = ist, reserved = 0; 
    }

};

struct [[gnu::packed]] IDTRegister {
    u16 limit; 
    u64 base;
};

constinit IDTEntry IDTEntries[256] {};

} // namespace

extern "C" const u64 isrStubTable[48];

extern "C" void interruptHandler(InterruptFrame* frame) {
    if (frame->vector >= 32 && frame->vector < 48) { // hardware IRQ
        u8 irq = frame->vector - 32;
        switch (irq) {
            case 0: PIntervalTimer::onTick(); break;
            case 1: Keyboard::onEvent(); break;
        }
        
        PInterruptController::sendEOI(irq);
        return;
    }


    static constexpr const char* exceptionNames[32] = {
        "Divide Error", "Debug", "Non-Maskable Interrupt", "Breakpoint",                       
        "Overflow", "BOUND Range Exceeded", "Invalid Opcode", "Device Not Available",             
        "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS", "Segment Not Present",             
        "Stack-Segment Fault", "General Protection Fault", "Page Fault", "Reserved",                       
        "x87 Floating-Point Error", "Alignment Check", "Machine Check", "SIMD Floating-Point Exception",   
        "Virtualization Exception", "Control Protection Exception", "Reserved", "Reserved",                       
        "Reserved", "Reserved", "Reserved", "Reserved",                       
        "Hypervisor Injection Exception", "VMM Communication Exception", "Security Exception", "Reserved",                       
    };
    
    serialWriteF("\n[Interrupt] ", frame->vector < 32 ? exceptionNames[frame->vector] : "Unknown", " (vector: ", frame->vector, ")\n");
    serialWriteF("error:  ", Hex{frame->errorCode}, " rip: ", Hex{frame->rip}, " cs: ", Hex{frame->cs}, "\n");
    serialWriteF("rflags: ", Hex{frame->rflags}, " rsp: ", Hex{frame->rsp}, " ss: ", Hex{frame->ss}, "\n");    

    if (frame->vector == 14) { // page fault
        u64 cr2; asm volatile("mov %0, cr2" : "=r"(cr2));
        serialWriteF("cr2: ", Hex{cr2}, "\n");
    }

    if (frame->vector == 3) return; // breakpoint
    halt();
}

void InterruptDescriptorTable::init() {
    for (size_t i = 0; i < 48; ++i) IDTEntries[i] = IDTEntry(isrStubTable[i], i == 8 ? 1 : 0);
    IDTRegister idtr{sizeof(IDTEntries) - 1, reinterpret_cast<u64>(&IDTEntries)};
    asm volatile("lidt %0" : : "m"(idtr) : "memory"); // load the idtr
}