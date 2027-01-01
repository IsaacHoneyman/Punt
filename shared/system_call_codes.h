#pragma once

// all prefixed with Punt to avoid collisions

typedef enum {
    // Process 0x00 - 0x0F
    PuntExit          = 0x00,
    PuntSleep         = 0x01,
    PuntYield         = 0x02,
    PuntGetPid        = 0x03,
    PuntUptime        = 0x04,  
    PuntSpawn         = 0x05,
    PuntWait          = 0x06,
    PuntKill          = 0x07,
    PuntProcessInfo   = 0x08,
    // Files - 0x10 - 0x1F
    PuntWrite         = 0x10,
    PuntRead          = 0x11,
    PuntOpen          = 0x12,
    PuntSeek          = 0x13,
    PuntClose         = 0x14,
    PuntFileInfo      = 0x15,
    // Memory - 0x20 - 0x2F
    PuntGrowHeap      = 0x20,
    PuntShareCreate   = 0x21,
    PuntShareMap      = 0x22,
    PuntShareUnmap    = 0x23,
    PuntShareGrant    = 0x24,
    PuntMemoryInfo    = 0x25,
    // IPC - 0x30 - 0x3F
    PuntSend          = 0x30,
    PuntReceive       = 0x31,
    // Graphic
    PuntClaimDisplay  = 0x40,
    PuntDisplayOwner  = 0x41
} PuntSystemCode;

typedef enum { // no type spec so supports old C versions
    PuntNoError           = 0,
    PuntBadAddress        = -1,
    PuntBadFileDescriptor = -2,
    PuntNoMemory          = -3,
    PuntMissingPid        = -4,
    PuntTooMany           = -5,
    PuntBadHandle         = -6,
    PuntAlreadyMapped     = -7,
    PuntMailboxFull       = -8,
    PuntTimeout           = -9,
    PuntBadType           = -10,
    PuntNoProgram         = -11,
    PuntBadProgram        = -12,
    PuntBadArguments      = -13,
    PuntScaredAndAlone    = -14,
    PuntKilled            = -15,
    PuntNoFile            = -16,
    PuntNoSystemCall      = -32768,
} PuntError;

typedef enum {
    PuntSeekStart   = 0,
    PuntSeekCurrent = 1,
    PuntSeekEnd     = 2
} PuntSeekPosition;


