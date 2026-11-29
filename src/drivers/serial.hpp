#pragma once
#include "lib/format.hpp"

// Initalises COM1 (115200 buad, 8N1)
void serialInit();
void serialWrite(const char c);
void serialWrite(const char* s);

template<Writeable... T>
void serialWriteF(const T&... args) { writeF([](char c) { serialWrite(c); }, args...); }