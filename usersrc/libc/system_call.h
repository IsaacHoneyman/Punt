#pragma once
#include <stdint.h>
#include "system_call_codes.h"

static inline int64_t system_call6(PuntSystemCode call, 
uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6) {
    int64_t result;
    register uint64_t r8 __asm__("r8") = a5;
    register uint64_t r9 __asm__("r9") = a6;
    register uint64_t r10 __asm__("r10") = a4;
    __asm__ volatile("syscall"
        : "=a"(result)
        : "a"((uint64_t)call), "D"(a1), "S"(a2), "d"(a3), "r"(r10), "r"(r8), "r"(r9)
        : "rcx", "r11", "memory"
    );
    return result;
}

static inline int64_t system_call0(PuntSystemCode call) { 
    return system_call6(call, 0, 0, 0, 0, 0, 0); 
}
static inline int64_t system_call1(PuntSystemCode call,
uint64_t a1) { 
    return system_call6(call, a1, 0, 0, 0, 0, 0); 
}
static inline int64_t system_call2(PuntSystemCode call,
uint64_t a1, uint64_t a2) { 
    return system_call6(call, a1, a2, 0, 0, 0, 0); 
}
static inline int64_t system_call3(PuntSystemCode call,
uint64_t a1, uint64_t a2, uint64_t a3) { 
    return system_call6(call, a1, a2, a3, 0, 0, 0); 
}
static inline int64_t system_call4(PuntSystemCode call,
uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4) { 
    return system_call6(call, a1, a2, a3, a4, 0, 0); 
}
static inline int64_t system_call5(PuntSystemCode call,
uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5) { 
    return system_call6(call, a1, a2, a3, a4, a5, 0); 
}