#pragma once
#include <stddef.h>
#include "lib/types.hpp"

extern "C" {
void* memset(void* dst, int c, usize n);
void* memcpy(void* dst, const void* src, usize n);
void* memmove(void* dst, const void* src, usize n);
int memcmp(const void* a, const void* b, usize n);
}