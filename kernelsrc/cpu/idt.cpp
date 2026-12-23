#include "cpu/idt.hpp"
#include "cpu/gdt.hpp"
#include "drivers/keyboard.hpp"
#include "drivers/pic.hpp"
#include "drivers/serial.hpp"
#include "kernel/panic.hpp"
#include "scheduler/scheduler.hpp"
#include "drivers/mouse.hpp"
#include "system_call_codes.h"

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
        PInterruptController::sendEOI(irq);
        switch (irq) {
            case 0: PIntervalTimer::onTick(); break;
            case 1: Keyboard::onEvent(); break;
            case 12: Mouse::onEvent(); break;
        }
        if ((frame->cs & 3) == 3 && Scheduler::getCurrent()->killed) Scheduler::exit(PuntKilled);
        return;
    }

    if ((frame->cs & 3) == 3) { // in user mode
        Serial::writeF("Exception ", frame->vector, " from process ", Scheduler::getCurrent()->id, "\n");
        Panic::dump(*frame);
        Serial::writeF("Process ", Scheduler::getCurrent()->id, " killed\n");
        Scheduler::exit(frame->vector + 128);
    }

    if (frame->vector == 3) { // breakpoint: dump to serial and carry on
        Panic::dump(*frame);
        return;
    }

    Panic::exception(*frame);
}

void InterruptDescriptorTable::init() {
    for (usize i = 0; i < 48; ++i) IDTEntries[i] = IDTEntry(isrStubTable[i], i == 8 ? 1 : 0);
    IDTRegister idtr{sizeof(IDTEntries) - 1, reinterpret_cast<u64>(&IDTEntries)};
    asm volatile("lidt %0" : : "m"(idtr) : "memory"); // load the idtr
}