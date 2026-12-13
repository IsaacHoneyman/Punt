#include "bytes.h"
#include <stdint.h>

void* memset(void* dst, int c, size_t n) {
    uint8_t* d = (dst);
    const uint8_t cr = c; // only low byte is used
    for (size_t i = 0; i < n; ++i) {
        d[i] = cr;
    }
    return dst;
}

void* memcpy(void* dst, const void* src, size_t n) {
    uint8_t* d = dst;
    const uint8_t* s = src;
    for (size_t i = 0; i < n; ++i) {
        d[i] = s[i];
    }
    return dst;
}

void* memmove(void* dst, const void* src, size_t n) {
    // memcpy copies forwards, which is safe when dst is below src
    if (dst < src) {
        memcpy(dst, src, n);
        return dst;
    }

    uint8_t* d = dst;
    const uint8_t* s = src;
    for (size_t i = n; i-- > 0;) {
        d[i] = s[i];
    }
    return dst;
}

int memcmp(const void* a, const void* b, size_t n) {
    const uint8_t* pa = a;
    const uint8_t* pb = b;
    for (size_t i = 0; i < n; ++i) {
        if (pa[i] != pb[i])
            return pa[i] > pb[i] ? 1 : -1;
    }
    return 0;
}
