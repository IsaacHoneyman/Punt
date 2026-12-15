#include "drivers/pic.hpp"
#include "cpu/x86.hpp"
#include "lib/types.hpp"

namespace {

constexpr u16 MASTER_COMMAND = 0x20;
constexpr u16 MASTER_DATA = 0x21;
constexpr u16 SLAVE_COMMAND = 0xA0;
constexpr u16 SLAVE_DATA = 0xA1;

volatile u64 tickCount = 0;

PIntervalTimer::TickHook* tickHook{nullptr};

}

void PInterruptController::init() {
    outBytePaused(MASTER_COMMAND, 0x11); // setup
    outBytePaused(SLAVE_COMMAND, 0x11);
    
    outBytePaused(MASTER_DATA, 0x20); // new offsets
    outBytePaused(SLAVE_DATA, 0x28);

    outBytePaused(MASTER_DATA, 0x04); // where slave is
    outBytePaused(SLAVE_DATA, 0x02);

    outBytePaused(MASTER_DATA, 0x01); // Normal x86 pc
    outBytePaused(SLAVE_DATA, 0x01);

    outBytePaused(MASTER_DATA, 0xF8); // disable all but timer, keyboard, cascade, mouse
    outBytePaused(SLAVE_DATA, 0xEF);
}

void PInterruptController::sendEOI(u8 irq) {
    if (irq >= 8) outByte(SLAVE_COMMAND, 0x20);
    outByte(MASTER_COMMAND, 0x20); // we are done
}

void PIntervalTimer::init(u32 hz) {
    u32 div = 1'193'182 / hz; // set hz of the clock on the CPU
    outBytePaused(0x43, 0x36); // channel 0, send these bytes forever
    outBytePaused(0x40, div & 0xFF);
    outBytePaused(0x40, div >> 8);
}

void PIntervalTimer::setTickHook(TickHook *fn) { tickHook = fn; }

void PIntervalTimer::onTick() { tickCount = tickCount + 1; if (tickHook) tickHook(tickCount); }
u64 PIntervalTimer::getTick() { return tickCount; }