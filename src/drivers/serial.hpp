#pragma once
#include "lib/types.hpp"

// Initalises COM1 (115200 buad, 8N1)
void serialInit();
void serialWrite(const char c);
void serialWrite(const char* s);
void serialPanic(const char* s);

void serialWriteD(u64 n);
void serialWriteH(u64 n);
void serialWriteB(u64 n);

struct Hex { u64 v; };
struct Bin { u64 v; };

template <typename T>
concept SerialWritable = 
__is_convertible(T, const char *) || __is_integral(T) || __is_same(T, Hex) || __is_same(T, Bin);

template <SerialWritable... T>
void serialWriteF(const T&... args) {
    auto sw = []<typename U>(const U& v) {
        if constexpr (__is_same(U, Hex)) serialWriteH(v.v);
        else if constexpr (__is_same(U, Bin)) serialWriteB(v.v);
        else if constexpr (__is_convertible(U, const char *) || __is_same(U, char)) serialWrite(v);
        else serialWriteD(v);
    };

    (sw(args), ...);
}