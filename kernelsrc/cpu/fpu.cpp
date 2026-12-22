#include "cpu/fpu.hpp"
#include "lib/types.hpp"
#include "bytes.h" // IWYU pragma: export


void FloatingPointUnit::init() {
    u64 cr0, cr4;
    asm volatile("mov %0, cr0" : "=r"(cr0));
    cr0 &= ~(u64{1} << 2); // clear call to emulate FPU
    cr0 |= u64{1} << 1; // set when real FPU 
    cr0 &= ~(u64{1} << 3); // task switched (clear)
    asm volatile("mov cr0, %0" : : "r"(cr0) : "memory");

    asm volatile("mov %0, cr4" : "=r"(cr4));
    cr4 |= u64{1} << 9; // os saves state of float registers, so SSE is legal
    cr4 |= u64{1} << 10; // the os handles SIMD errors
    asm volatile("mov cr4, %0" : : "r"(cr4) : "memory");
}

void FloatingPointUnit::save(u8* state) {
    asm volatile("fxsave64 [%0]" : : "r"(state) : "memory");
}

void FloatingPointUnit::restore(const u8* state) {
    asm volatile("fxrstor64 [%0]" : : "r"(state) : "memory");
}

void FloatingPointUnit::reset(u8* state) {
    memset(state, 0, SIZE);
    *reinterpret_cast<u16*>(state) = 0x037F; // magic control word
    *reinterpret_cast<u32*>(state + 24) = 0x1F80; // Other needed bits
}


