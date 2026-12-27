#include "font.h"
#include <util.h>
#include <draw.h>

static void drawChar(Canvas* canvas, const Glyph* font, char c, int64_t x, int64_t y, colour col, uint8_t scale) {
    for (int64_t j = max(0, canvas->top - y); j < min(16 * scale, canvas->bottom - y); ++j) 
        for (int64_t i = max(0, canvas->left - x); i < min(font[c - ' '].width * scale, canvas->right - x); ++i) {
            if (font[c - ' '].rows[j / scale] & (0x80 >> (i / scale)))
                canvas->pixels[(y + j) * canvas->width + (x + i)] = col;
        }
}

// --- Interface ---

void draw_rect(Canvas *canvas, int64_t x, int64_t y, int64_t w, int64_t h, colour col) {
    for (int64_t j = max(y, canvas->top); j < min(y + h, canvas->bottom); ++j)
        for (int64_t i = max(x, canvas->left); i < min(x + w, canvas->right); ++i)
            canvas->pixels[j * canvas->width + i] = col;
}

void draw_sprite(Canvas* canvas, const Sprite* sprite, int64_t x, int64_t y, uint8_t scale) {
    int64_t left = max(x, canvas->left), right  = min(x + (int64_t)sprite->width * scale, canvas->right);
    int64_t top  = max(y, canvas->top),  bottom = min(y + (int64_t)sprite->height * scale, canvas->bottom);

    for (int64_t sy = (top - y) / scale; y + sy * scale < bottom; ++sy) {
        int64_t blockTop = max(y + sy * scale, top), blockBottom = min(y + (sy + 1) * scale, bottom);
        for (int64_t sx = (left - x) / scale; x + sx * scale < right; ++sx) {
            int64_t pixel = sy * sprite->width + sx;
            uint8_t index = (sprite->pixels[pixel / 2] >> (pixel % 2 * 4)) & 0xF;
            if (index == 15) continue; // transparent
            colour col = sprite->colour[index];
            int64_t blockLeft = max(x + sx * scale, left), blockRight = min(x + (sx + 1) * scale, right);
            for (int64_t j = blockTop; j < blockBottom; ++j)
                for (int64_t i = blockLeft; i < blockRight; ++i)
                    canvas->pixels[j * canvas->width + i] = col;
        }
    }
}

void draw_sprite256(Canvas *canvas, const Sprite256 *sprite, int64_t x, int64_t y, uint8_t scale) {
    int64_t left = max(x, canvas->left), right  = min(x + (int64_t)sprite->width * scale, canvas->right);
    int64_t top  = max(y, canvas->top),  bottom = min(y + (int64_t)sprite->height * scale, canvas->bottom);

    for (int64_t sy = (top - y) / scale; y + sy * scale < bottom; ++sy) {
        int64_t blockTop = max(y + sy * scale, top), blockBottom = min(y + (sy + 1) * scale, bottom);
        for (int64_t sx = (left - x) / scale; x + sx * scale < right; ++sx) {
            int64_t pixel = sy * sprite->width + sx;
            uint8_t index = sprite->pixels[pixel];
            if (index == 255) continue; // transparent
            colour col = sprite->colour[index];
            int64_t blockLeft = max(x + sx * scale, left), blockRight = min(x + (sx + 1) * scale, right);
            for (int64_t j = blockTop; j < blockBottom; ++j)
                for (int64_t i = blockLeft; i < blockRight; ++i)
                    canvas->pixels[j * canvas->width + i] = col;
        }
    }
}

void draw_text(Canvas* canvas, const Glyph* font, const char* text, int64_t x, int64_t y, 
colour col, bool shadow, uint8_t scale) {
    if (shadow) draw_text(canvas, font, text, x + scale, y + scale, COLOUR_TEXT_SHADOW, false, scale);
    int64_t widthInc = 0;
    for (; *text; ++text) {
        drawChar(canvas, font, *text, x + widthInc, y, col, scale);
        widthInc += font[*text - ' '].width * scale; 
    }
}

void draw_text_centred(Canvas* canvas, const Glyph* font, const char* text, 
int64_t x, int64_t y, colour col, bool shadow, uint8_t scale) {
    int64_t cx = x - (text_width(font, text, scale) / 2), cy = y - (8 * scale); 
    draw_text(canvas, font, text, cx, cy, col, shadow, scale);
}
