#pragma once 
#include "lib/types.hpp"

class Stack {
public:
    Stack() : pt4(nullptr), base(0), size(0) {}
    Stack(u64* pt4, u64 base, u64 size, u64 flags);
    ~Stack();

    Stack(const Stack&) = delete;
    Stack& operator=(const Stack&) = delete;
    Stack(Stack&&) noexcept = delete;
    Stack& operator=(Stack&&) noexcept = delete;

    bool valid() const { return size != 0; }
    u64 top() const { return base + size; }
private:
    u64* pt4;
    u64 base;
    u64 size;
};