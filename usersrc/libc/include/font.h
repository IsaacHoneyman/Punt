#pragma once
#include <stdint.h>

typedef struct {
    uint8_t width;
    uint8_t rows[16];
} Glyph;

int64_t text_width(const Glyph* font, const char* text, uint8_t scale);

extern const Glyph EVANS_FONT[95];
extern const Glyph EVANS_MONO_FONT[95];
