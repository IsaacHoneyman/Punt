#include "rendering.h"
#include "cursor.h"
#include "display.h"
#include "font.h"
#include "sprite.h"
#include "system_call_codes.h"
#include "bytes.h" // IWYU pragma: export
#include "desktop.h"
#include "window.h"
#include <string.h>
#include <punt.h>
#include <stdint.h>
#include <stdlib.h>
#include <util.h>

static constexpr colour DESKTOP       = 0x12101F;
static constexpr colour TITLE_BAR     = 0x1C1A2E;
static constexpr colour WINDOW_EDGE   = 0x37335A;
static constexpr colour WINDOW_FOCUSED_EDGE = 0x8B7FD6;
static constexpr colour CLOSE_BUTTON  = 0xE0567A;
static constexpr colour SHADOW_COLOUR = 0x000000;

static uint32_t* buffer;
static uint64_t bufferSize;
static PuntDisplay display;

static int64_t dirtyLeft, dirtyTop, dirtyRight, dirtyBottom;

static void fillRect(int64_t x, int64_t y, int64_t w, int64_t h, colour col) {
    for (int64_t j = max(y, dirtyTop); j < min(y + h, dirtyBottom); ++j)
        for (int64_t i = max(x, dirtyLeft); i < min(x + w, dirtyRight); ++i)
            buffer[j * display.width + i] = col;
}

static void prepareWindow(Window* window, colour edgeCol) {
    int64_t left = window->x - WINDOW_BORDER, top = window->y - WINDOW_TITLE - WINDOW_BORDER;
    int64_t right = window->x + window->w, bottom = window->y + window->h;
    int64_t outerW = window->w + 2 * WINDOW_BORDER, innerH = window->h + WINDOW_TITLE;

    fillRect(left, top, outerW, WINDOW_BORDER, edgeCol);
    fillRect(left, bottom, outerW, WINDOW_BORDER, edgeCol);
    fillRect(left, top + WINDOW_BORDER, WINDOW_BORDER, innerH, edgeCol);
    fillRect(right, top + WINDOW_BORDER, WINDOW_BORDER, innerH, edgeCol);
    fillRect(window->x, window->y - WINDOW_TITLE, window->w, WINDOW_TITLE, TITLE_BAR);

    fillRect(right - CLOSE_MARGIN - CLOSE_SIZE, window->y - WINDOW_TITLE + CLOSE_MARGIN,
         CLOSE_SIZE, CLOSE_SIZE, CLOSE_BUTTON);
    prepareSprite(&CROSS_SPRITE, right - CLOSE_MARGIN - CLOSE_SIZE, window->y - WINDOW_TITLE + CLOSE_MARGIN);

    prepareText(EVANS_FONT, window->title, window->x + 6, window->y - WINDOW_TITLE + 4, 0xFFF1E6, true, 1);

    for (int64_t y = max(0, dirtyTop - window->y); y < min(window->h, dirtyBottom - window->y); ++y)
        for (int64_t x = max(0, dirtyLeft - window->x); x < min(window->w, dirtyRight - window->x); ++x)
            buffer[(window->y + y) * display.width + (window->x + x)] = window->pixels[y * window->w + x];
}

static void prepareChar(const Glyph* font, char c, int64_t x, int64_t y, colour col, int64_t scale) {
    for (int64_t j = max(0, dirtyTop - y); j < min(16 * scale, dirtyBottom - y); ++j) 
        for (int64_t i = max(0, dirtyLeft - x); i < min(font[c - ' '].width * scale, dirtyRight - x); ++i) {
            if (font[c - ' '].rows[j / scale] & (0x80 >> (i / scale)))
                buffer[(y + j) * display.width + (x + i)] = col;
        }
}

void prepareText(const Glyph *font, const char *text, int64_t x, int64_t y, colour col, bool shadow, int64_t scale) {
    if (shadow) prepareText(font, text, x + scale, y + scale, SHADOW_COLOUR, false, scale);
    int64_t widthInc = 0;
    for (; *text; ++text) {
        prepareChar(font, *text, x + widthInc, y, col, scale);
        widthInc += font[*text - ' '].width * scale; 
    }
}

void prepareSprite(const Sprite* sprite, int64_t x, int64_t y) {
    for (int64_t j = max(0, dirtyTop - y); j < min(sprite->height, dirtyBottom - y); ++j)
        for (int64_t i = max(0, dirtyLeft - x); i < min(sprite->width, dirtyRight - x); ++i) {
            int64_t pixel = j * sprite->width + i;
            uint8_t index = (sprite->pixels[pixel / 2] >> (pixel % 2 * 4)) & 0xF;
            if (index == 15) continue;
            buffer[(y + j) * display.width + (x + i)] = sprite->colour[index];
        }
}

void prepareRender() {
    fillRect(0, 0, display.width, display.height, DESKTOP);

    Window* w, *focused = focusedWindow();
    for (uint64_t i = 0; (w = windowAtPriority(i)); ++i)
        prepareWindow(w, w == focused ? WINDOW_FOCUSED_EDGE : WINDOW_EDGE);

    Point p = getCursorPosition(); // already clamped
    prepareSprite(&ARROW_SPRITE, p.x, p.y);
}

int64_t initRendering() {
    int64_t result = claim_display(&display);
    if (result < 0) return result; 
    bufferSize = sizeof(uint32_t) * display.width * display.height;
    if (!(buffer = malloc(bufferSize))) return PuntNoMemory;
    markDirty(0, 0, display.width, display.height);
    return 0;
}

void markDirty(int64_t x, int64_t y, int64_t w, int64_t h) {
    int64_t left = clamp(x, 0, display.width), right  = clamp(x + w, 0, display.width);
    int64_t top  = clamp(y, 0, display.height), bottom = clamp(y + h, 0, display.height);
    if (left >= right || top >= bottom) return;

    bool empty = !isDirty();
    dirtyLeft   = empty ? left   : min(dirtyLeft, left);
    dirtyTop    = empty ? top    : min(dirtyTop, top);
    dirtyRight  = empty ? right  : max(dirtyRight, right);
    dirtyBottom = empty ? bottom : max(dirtyBottom, bottom);
}

bool isDirty() { return dirtyLeft < dirtyRight && dirtyTop < dirtyBottom; }

void drawRender() {
    for (int64_t y = dirtyTop; y < dirtyBottom; ++y)
        memcpy((uint8_t*)(display.address) + y * display.pitch + dirtyLeft * sizeof(uint32_t),
               buffer + y * display.width + dirtyLeft, (dirtyRight - dirtyLeft) * sizeof(uint32_t));
    dirtyLeft = dirtyTop = dirtyRight = dirtyBottom = 0;
}

uint64_t screenWidth() { return display.width; }
uint64_t screenHeight() { return display.height; }