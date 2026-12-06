#pragma once
#include "lib/format.hpp"

struct InterruptFrame;

namespace Panic {

[[noreturn]] void write(const char* msg);   // the only real function, in panic.cpp

template <Writeable... T>
[[noreturn]] void panic(const T&... args) {
    char buf[256]; u64 len = 0;
    Format::to([&](char c) { if (len < sizeof(buf) - 1) buf[len++] = c; }, args...);
    buf[len] = '\0';
    write(buf);
}

// Red screen + register dump on serial and console, then halt.
[[noreturn]] void exception(const InterruptFrame& frame);

// Same dump to serial only, and returns (for #BP / int3).
void dump(const InterruptFrame& frame);

}