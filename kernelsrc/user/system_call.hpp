#pragma once
#include "lib/types.hpp"

namespace SystemCall {

struct Frame {
    u64 r10, r9, r8;
    u64 rdx, rsi, rdi;
    i64 rax; 
    u64 r11, rcx, userRsp;
};

void init();
void setKernelStack(u64 top);

} 