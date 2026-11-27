#pragma once 
#include "lib/types.hpp"

namespace PInterruptController {
    void init();
    void sendEOI(u8 irq); // end of interrupt
} // ProgrammableInterruptController

namespace PIntervalTimer { 
    void init(u32 hz);
    void onTick();
    u64 getTick();
}