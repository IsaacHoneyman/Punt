#pragma once 
#include "lib/types.hpp"

struct Hex { u64 v; u8 width = 0; };   // 0 = as few digits as needed
struct Bin { u64 v; u8 width = 0; };
struct Dec { u64 v; u8 width = 0; };  
struct Pad { u64 v; u8 width; };

template <typename T>
concept Writeable = __is_convertible(T, const char*) || __is_integral(T) 
    || __is_same(T, Hex) || __is_same(T, Bin) || __is_same(T, Dec) || __is_same(T, Pad);

namespace Format {

template<typename Put> void str(Put& put, const char* s) { for (; *s; ++s) put(*s); }

template<typename Put> void digit(Put& put, u64 n, u8 base, u8 width, char fill = '0') {
    constexpr const char* DIGITS = "0123456789ABCDEF";
    char buf[64]; 
    u8 i = 64;
    do { 
        buf[--i] = DIGITS[n % base];
        n /= base;
    } while (n);

    for (u8 count = 64 - i; count < width; ++count) put(fill);
    for (; i < 64; ++i) put(buf[i]);
}

template<typename Put, Writeable... T>
void to(Put put, const T&... args) {
    auto one = [&]<typename U>(const U& v) {
        if constexpr (__is_same(U, Hex)) { Format::str(put, "0x"); Format::digit(put, v.v, 16, v.width); }
        else if constexpr (__is_same(U, Bin)) { Format::str(put, "0b"); Format::digit(put, v.v, 2, v.width); }
        else if constexpr (__is_same(U, Dec)) Format::digit(put, v.v, 10, v.width);
        else if constexpr (__is_same(U, Pad)) Format::digit(put, v.v, 10, v.width, ' ');
        else if constexpr (__is_same(U, char)) put(v);
        else if constexpr (__is_same(U, bool)) Format::str(put, v ? "true" : "false");
        else if constexpr (__is_convertible(U, const char*)) Format::str(put, v);
        else if constexpr (__is_signed(U)) {
            if (v < 0) put('-');
            Format::digit(put, v < 0 ? u64{0} - u64(v) : u64(v), 10, 0); // via u64 so INT64_MIN doesn't overflow
        }
        else Format::digit(put, v, 10, 0);
    };

    (one(args), ...);
}

} // Format