#pragma once

// all prefixed with Punt to avoid collisions

typedef enum {
    // Process 0x00 - 0x0F
    PuntExit          = 0x00,
    PuntSleep         = 0x01,
    PuntYield         = 0x02,
    PuntGetPid        = 0x03,
    PuntGrowHeap      = 0x04,
    PuntUptime        = 0x05,  
    // Files - 0x10 - 0x1F
    PuntWrite         = 0x10,
    PuntRead          = 0x11,
} PuntSystemCode;

typedef enum { // no type spec so supports old C versions
    PuntNoError           = 0,
    PuntBadAddress        = -1,
    PuntBadFileDescriptor = -2,
    PuntNoMemory          = -3,
    PuntMissingPid        = -4,
    PuntNoSystemCall      = -32768,
} PuntError;

