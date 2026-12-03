#pragma once 
#include "lib/types.hpp"

namespace PInterruptController {
    void init();
    void sendEOI(u8 irq); // end of interrupt
} // ProgrammableInterruptController

namespace PIntervalTimer { 
    using TickHook = void(u64);

    void init(u32 hz);
    void onTick();
    u64 getTick();
    void setTickHook(TickHook* fn);
}