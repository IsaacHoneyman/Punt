#pragma once
#include <stdint.h>

typedef struct {
    uint8_t width;
    uint8_t rows[16];
} Glyph;

extern const Glyph EVANS_FONT[95];
extern const Glyph EVANS_MONO_FONT[95];
