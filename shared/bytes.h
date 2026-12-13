#pragma once
#include <stddef.h>

// C linkage when the kernel's C++ includes this, so it links against the C definitions in bytes.c
#ifdef __cplusplus
extern "C" {
#endif

void* memset(void* dst, int c, size_t n);
void* memcpy(void* dst, const void* src, size_t n);
void* memmove(void* dst, const void* src, size_t n);
int memcmp(const void* a, const void* b, size_t n);

#ifdef __cplusplus
}
#endif
