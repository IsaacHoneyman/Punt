#pragma once
#include "lib/types.hpp"

inline void outByte(u16 port, byte val) {
    asm volatile("out %1, %0" : : "a"(val), "Nd"(port)); // out dx, al
}

inline byte inByte(u16 port) {
    byte ret;
    asm volatile("in %0, %1" : "=a"(ret) : "Nd"(port)); // in al, dx
    return ret;
}

[[noreturn]]
inline void halt() {
    for (;;) asm volatile("cli; hlt");
}