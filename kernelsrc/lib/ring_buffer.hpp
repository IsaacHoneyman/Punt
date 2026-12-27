#pragma once
#include "lib/types.hpp"

// Power of 2 buffer, safe with interrupts for single consumer single producer
template<typename T, usize N> requires (N != 0 && (N & (N - 1)) == 0)
class RingBuffer {
    T buffer[N];
    volatile u64 head{0}, tail{0};
    static constexpr u64 MASK = N - 1; 
public:
    bool empty() const { return head == tail; }
    bool full() const  { return head - tail == N; }
    usize count() const { return head - tail; }

    [[nodiscard]]
    bool push(const T& in) {
        if (full()) return false;
        buffer[head & MASK] = in;
        asm volatile("" ::: "memory"); // memory barrier
        head = head + 1;
        return true;
    } 

    [[nodiscard]]
    bool pop(T& out) {
        if (empty()) return false;
        out = buffer[tail & MASK];
        asm volatile("" ::: "memory"); // memory barrier
        tail = tail + 1;
        return true;
    }
};