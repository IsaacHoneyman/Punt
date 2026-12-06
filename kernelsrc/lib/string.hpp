#pragma once 
#include "lib/types.hpp"

namespace String {

constexpr usize len(const char* s) {
    usize len{0};
    for (; *s; ++s) ++len;
    return len;
}

constexpr bool equals(const char* a, const char* b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b; // \0 == \0
}

constexpr bool startsWith(const char* s, const char* prefix) {
    while (*prefix) if (*prefix++ != *s++) return false;
    return true;
}

constexpr const char* skipChar(const char* s, char c = ' ') {
    while (*s == c) ++s;
    return s;
} 

constexpr char* skipChar(char* s, char c = ' ') {
    return const_cast<char*>(skipChar(static_cast<const char *>(s), c));
}

constexpr const char* findFirst(const char* s, char c = ' ') {
    while (*s && *s != c) ++s;
    return s;
}

constexpr const char* afterLast(const char* s, char c = '/') {
    const char* result = s;
    while (*(s = findFirst(s, c))) result = ++s;
    return result;                       
}

constexpr char* split(char* s, char c = ' ') {
    while (*s) {
        if (*s == c) {
            *s = '\0';
            return s + 1;
        }
        ++s;
    }
    return s;
}

// Decimal only. False (out untouched) on empty input, a non-digit, or overflow.
constexpr bool parse(const char* s, u64& out) {
    if (!*s) return false;

    u64 n{0};
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') return false;
        u64 digit = *s - '0';
        if (n > (~u64{0} - digit) / 10) return false; 
        n = n * 10 + digit;
    }

    out = n;
    return true;
}

} // String