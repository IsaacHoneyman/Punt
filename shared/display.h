#pragma once
#include <stdint.h>

typedef struct PuntDisplay {
    uint64_t address;
    uint64_t width, height;
    uint64_t pitch;
} PuntDisplay;