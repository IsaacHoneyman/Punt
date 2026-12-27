#pragma once
#include <font.h>
#include <sprite.h>
#include <stdint.h>

typedef uint32_t colour;
static inline uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint32_t)r << 16 | (uint32_t)g << 8 | b;
}

#define COLOUR_BLACK       0x00000000u
#define COLOUR_WHITE       0x00FFFFFFu
#define COLOUR_LIGHT_GREY  0x00F3F4F6u
#define COLOUR_GREY        0x009CA3AFu
#define COLOUR_DARK_GREY   0x00374151u
#define COLOUR_NIGHT       0x00111827u
#define COLOUR_RED         0x00EF4444u
#define COLOUR_ORANGE      0x00F97316u
#define COLOUR_YELLOW      0x00EAB308u
#define COLOUR_GREEN       0x0022C55Eu
#define COLOUR_TEAL        0x0014B8A6u
#define COLOUR_CYAN        0x0006B6D4u
#define COLOUR_BLUE        0x003B82F6u
#define COLOUR_INDIGO      0x006366F1u
#define COLOUR_PURPLE      0x00A855F7u
#define COLOUR_PINK        0x00EC4899u

#define COLOUR_TEXT        0x00FFF1E6u
#define COLOUR_TEXT_SHADOW 0x000B0716u


typedef struct {
    colour* pixels;
    int64_t width, height;
    int64_t left, top, right, bottom;
} Canvas;

void draw_rect(Canvas* canvas, int64_t x, int64_t y, int64_t w, int64_t h, colour col);
void draw_sprite(Canvas* canvas, const Sprite* sprite, int64_t x, int64_t y, uint8_t scale);
void draw_sprite256(Canvas* canvas, const Sprite256* sprite, int64_t x, int64_t y, uint8_t scale);
void draw_text(Canvas* canvas, const Glyph* font, const char* text, int64_t x, int64_t y, 
    colour col, bool shadow, uint8_t scale);
void draw_text_centred(Canvas* canvas, const Glyph* font, const char* text, 
    int64_t x, int64_t y, colour col, bool shadow, uint8_t scale);
