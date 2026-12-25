#pragma once
#include <stdint.h>

static inline int64_t min(int64_t a, int64_t b) { return a < b ? a : b; }
static inline int64_t max(int64_t a, int64_t b) { return a > b ? a : b; }
static inline int64_t clamp(int64_t v, int64_t low, int64_t high) { return min(max(v, low), high); }
static inline int64_t abs(int64_t x) { return x < 0 ? -x : x; }