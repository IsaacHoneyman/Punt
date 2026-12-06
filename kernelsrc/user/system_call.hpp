#pragma once
#include "lib/types.hpp"

namespace SystemCall {

struct Frame {
    u64 r10, r9, r8;
    u64 rdx, rsi, rdi;
    i64 rax; 
    u64 r11, rcx, userRsp;
};

enum Error : i16 { // not enum class for implict int conversion
    NoError           = 0,
    BadAddress        = -1,
    BadFileDescriptor = -2,
    NoSystemCall      = -32'768,
};

enum Code : u8 { // not enum class for implict int conversion
    // Process 0x00 - 0x0F
    Exit  = 0x00,
    Sleep = 0x01,
    Yield = 0x02,
    GetId = 0x03,

    // Files - 0x10 - 0x1F
    Write = 0x10,
};

void init();
void setKernelStack(u64 top);

} 