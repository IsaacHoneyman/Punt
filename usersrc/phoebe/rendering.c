#include "rendering.h"
#include "cursor.h"
#include "display.h"
#include "system_call_codes.h"
#include "bytes.h" // IWYU pragma: export
#include "desktop.h"
#include "window.h"
#include <punt.h>
#include <stdint.h>
#include <stdlib.h>
#include <util.h>

static constexpr char ARROW[12][9] = { // to draw arrow
    "X.......",
    "XX......",
    "XoX.....",
    "XooX....",
    "XoooX...",
    "XooooX..",
    "XoooooX.",
    "XooooooX",
    "XoooXXXX",
    "XoXooX..",
    "XX.XooX.",
    "....XX..",
};


static constexpr colour DESKTOP       = 0x12101F;
static constexpr colour TITLE_BAR     = 0x1C1A2E;
static constexpr colour WINDOW_EDGE   = 0x37335A;
static constexpr colour WINDOW_FOCUSED_EDGE = 0x8B7FD6;
static constexpr colour ARROW_FILL    = 0xFFC46B;
static constexpr colour ARROW_OUTLINE = 0x2A1240;
static constexpr colour CLOSE_BUTTON  = 0xE0567A;

static uint32_t* buffer;
static uint64_t bufferSize;
static PuntDisplay display;

static void fillRect(int64_t x, int64_t y, int64_t w, int64_t h, colour col) {
    for (int64_t j = max(y, 0); j < min(y + h, display.height); ++j) {
        for (int64_t i = max(x, 0); i < min(x + w, display.width); ++i) {
            buffer[j * display.width + i] = col;
        }
    }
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

    for (int64_t y = max(0, -window->y); y < min(window->h, display.height - window->y); ++y) 
        for (int64_t x = max(0, -window->x); x < min(window->w, display.width - window->x); ++x) 
            buffer[(window->y + y) * display.width + (window->x + x)] = window->pixels[y * window->w + x];
}

int64_t initRendering() {
    int64_t result = claim_display(&display);
    if (result < 0) return result; 
    bufferSize = sizeof(uint32_t) * display.width * display.height;
    if (!(buffer = malloc(bufferSize))) return PuntNoMemory;
    prepareRender(); drawRender();
    return 0;
}

void prepareRender() {
    for (uint64_t y = 0; y < display.height; ++y)
        for (uint64_t x = 0; x < display.width; ++x)
            buffer[y * display.width + x] = DESKTOP;

    Window* w, *focused = focusedWindow();
    for (uint64_t i = 0; (w = windowAtPriority(i)); ++i)
        prepareWindow(w, w == focused ? WINDOW_FOCUSED_EDGE : WINDOW_EDGE);

    Point p = getCursorPosition(); // already clamped
    for (int64_t y = p.y; y < min(p.y + 12, display.height); ++y)
        for (int64_t x = p.x; x < min(p.x + 8, display.width); ++x)
            if (ARROW[y - p.y][x - p.x] != '.') 
                buffer[y * display.width + x] = ARROW[y - p.y][x - p.x] == 'X' ? ARROW_OUTLINE : ARROW_FILL; 

}

void drawRender() {
    for (uint64_t y = 0; y < display.height; ++y)
    memcpy((uint8_t*)(display.address) + y * display.pitch, 
    buffer + y * display.width, display.width * sizeof(uint32_t));
}

uint64_t screenWidth() { return display.width; }
uint64_t screenHeight() { return display.height; }