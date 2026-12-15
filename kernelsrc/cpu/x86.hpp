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

inline void pause() { // hint that in busy wait cycle
    asm volatile("pause");
}

[[noreturn]] inline void halt() {
    for (;;) asm volatile("cli; hlt");
}

// Specific (model specific) registers

namespace MSR {

constexpr u32 EFER =   0xC0000080; // Extended feature enable 
constexpr u32 STAR =   0xC0000081; // System call target address (only holds CS | SS selectors)
constexpr u32 LSTAR =  0xC0000082; // Long system call target address
constexpr u32 SFMASK = 0xC0000084; // System call flags (what to toggle off in RFlAGS going in/out)

inline u64 read(u32 msr) {
    u32 lo, hi;
    asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return (u64(hi) << 32) | lo;
}

inline void write(u32 msr, u64 value) {
    asm volatile("wrmsr" :: "c"(msr), "a"(u32(value)), "d"(u32(value >> 32)));
}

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