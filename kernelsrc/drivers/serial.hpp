#pragma once
#include "lib/format.hpp"

namespace Serial {

// Initalises COM1 (115200 buad, 8N1)
void init();
void write(const char c);
void write(const char* s);

template<Writeable... T>
void writeF(const T&... args) { Format::to([](char c) { write(c); }, args...); }

} // Serial
