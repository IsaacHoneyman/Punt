#pragma once 
#include "lib/types.hpp"

struct InterruptFrame {
    u64 r15, r14, r13, r12, r11, r10, r9, r8,
        rbp, rdi, rsi, rdx, rcx, rbx, rax, vector,
        errorCode, rip, cs, rflags, rsp, ss;
};

namespace InterruptDescriptorTable { 
    void init(); 
} // InterruptDescriptorTable