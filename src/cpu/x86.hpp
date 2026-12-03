#pragma once
#include "lib/types.hpp"

inline void outByte(u16 port, byte val) {
    asm volatile("out %1, %0" : : "a"(val), "Nd"(port)); // out dx, al
}

// send byte with following dummy write to give hardware time
inline void outBytePaused(u16 port, byte val) {
    outByte(port, val);
    outByte(0x80, 0); // unused port write
}

inline byte inByte(u16 port) {
    byte ret;
    asm volatile("in %0, %1" : "=a"(ret) : "Nd"(port)); // in al, dx
    return ret;
}

[[noreturn]] inline void halt() {
    for (;;) asm volatile("cli; hlt");
}

inline u64 readMsr(u32 msr) {
    u32 lo, hi;
    asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return (u64(hi) << 32) | lo;
}

inline void writeMsr(u32 msr, u64 value) {
    asm volatile("wrmsr" :: "c"(msr), "a"(u32(value)), "d"(u32(value >> 32)));
}

struct [[nodiscard]] InterruptGuard {
    InterruptGuard() { asm volatile("pushfq; pop %0; cli" : "=r"(flags) :: "memory"); }
    ~InterruptGuard() { if (flags & (u64{1} << 9)) asm volatile("sti" ::: "memory"); }

    InterruptGuard(const InterruptGuard&) = delete;
    InterruptGuard& operator=(const InterruptGuard&) = delete;
    InterruptGuard(InterruptGuard&&) noexcept = delete;
    InterruptGuard& operator=(InterruptGuard&&) noexcept = delete;
private:
    u64 flags;
};