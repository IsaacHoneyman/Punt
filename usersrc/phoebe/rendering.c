#include "rendering.h"
#include "cursor.h"
#include "display.h"
#include "dock.h"
#include "draw.h"
#include "font.h"
#include "sprite.h"
#include "system_call_codes.h"
#include "bytes.h" // IWYU pragma: export
#include "window.h"
#include <string.h>
#include <punt.h>
#include <stdint.h>
#include <stdlib.h>
#include <util.h>

static constexpr colour WINDOW_FOCUSED_EDGE = 0x8B7FD6;

static PuntDisplay display;
static Canvas canvas;

static void drawBackground(bool blurred) {
    int64_t w = BACKGROUND_SPRITE.width, h = BACKGROUND_SPRITE.height;
    int64_t scale = max((canvas.width + w - 1) / w, (canvas.height + h - 1) / h);
    int64_t x = (canvas.width - w * scale) / 2, y = (canvas.height - h * scale) / 2;
    if (blurred) draw_sprite256(&canvas, &BACKGROUND_BLURRED_SPRITE, x, y, scale);
    else draw_sprite(&canvas, &BACKGROUND_SPRITE, x, y, scale);
}

static void prepareWindow(Window* window, colour edgeCol) {
    int64_t left = window->x - WINDOW_BORDER, top = window->y - WINDOW_TITLE - WINDOW_BORDER;
    int64_t right = window->x + window->viewW, bottom = window->y + window->viewH;
    int64_t outerW = window->viewW + 2 * WINDOW_BORDER, innerH = window->viewH + WINDOW_TITLE;

    draw_rect(&canvas, left, top, outerW, WINDOW_BORDER, edgeCol);
    draw_rect(&canvas, left, bottom, outerW, WINDOW_BORDER, edgeCol);
    draw_rect(&canvas, left, top + WINDOW_BORDER, WINDOW_BORDER, innerH, edgeCol);
    draw_rect(&canvas, right, top + WINDOW_BORDER, WINDOW_BORDER, innerH, edgeCol);
    draw_rect(&canvas, window->x, window->y - WINDOW_TITLE, window->viewW, WINDOW_TITLE, TITLE_BAR);

    draw_sprite(&canvas, &CROSS_SPRITE, right - CONTROL_MARGIN - CONTROL_SIZE, window->y - WINDOW_TITLE + CONTROL_MARGIN, 2);
    if (window->canMaximise)
        draw_sprite(&canvas, &MAXIMISE_SPRITE, right - 2 * (CONTROL_MARGIN + CONTROL_SIZE), window->y - WINDOW_TITLE + CONTROL_MARGIN, 2);

    draw_text(&canvas, EVANS_FONT, window->title, window->x + CONTROL_MARGIN, window->y - WINDOW_TITLE + 4, COLOUR_TEXT, true, 2);

    Rect area = imageArea(window);
    int64_t stepX = (window->w << 16) / area.w, stepY = (window->h << 16) / area.h;

    for (int64_t y = max(0, canvas.top - area.y); y < min(area.h, canvas.bottom - area.y); ++y) {
        int64_t srcY = (y * stepY) >> 16;
        for (int64_t x = max(0, canvas.left - area.x); x < min(area.w, canvas.right - area.x); ++x) {
            int64_t srcX = (x * stepX) >> 16;
            canvas.pixels[(area.y + y) * canvas.width + (area.x + x)] = window->pixels[srcY * window->w + srcX];
        }
    }
}

void prepareRender(bool prepareCursor) {
    uint64_t first = 0;
    bool covered = false;
    Window* w, *focused = focusedWindow();
    for (uint64_t i = 0; (w = windowAtPriority(i)); ++i)
        if (w->maximised) { first = i; covered = true; }

    drawBackground(covered);
    if (!covered) {
        draw_text_centred(&canvas, EVANS_MONO_FONT, "Punt OS", canvas.width / 2, 50, COLOUR_TEXT, true, 6);
        drawDock(&canvas);
    }

    for (uint64_t i = first; (w = windowAtPriority(i)); ++i)
        prepareWindow(w, w == focused ? WINDOW_FOCUSED_EDGE : WINDOW_EDGE);
    
    if (prepareCursor) {
        Point p = getCursorPosition(); // already clamped
        draw_sprite(&canvas, &ARROW_SPRITE, p.x, p.y, 1);
    }
}

void markDirty(int64_t x, int64_t y, int64_t w, int64_t h) {
    int64_t left = clamp(x, 0, canvas.width), right  = clamp(x + w, 0, canvas.width);
    int64_t top  = clamp(y, 0, canvas.height), bottom = clamp(y + h, 0, canvas.height);
    if (left >= right || top >= bottom) return;

    bool empty = !isDirty();
    canvas.left   = empty ? left   : min(canvas.left, left);
    canvas.top    = empty ? top    : min(canvas.top, top);
    canvas.right  = empty ? right  : max(canvas.right, right);
    canvas.bottom = empty ? bottom : max(canvas.bottom, bottom);
}

bool isDirty() { return canvas.left < canvas.right && canvas.top < canvas.bottom; }

void drawRender() {
    for (int64_t y = canvas.top; y < canvas.bottom; ++y)
        memcpy((uint8_t*)(display.address) + y * display.pitch + canvas.left * sizeof(uint32_t),
               canvas.pixels + y * canvas.width + canvas.left, (canvas.right - canvas.left) * sizeof(uint32_t));
    canvas.left = canvas.top = canvas.right = canvas.bottom = 0;
}

int64_t initRendering() {
    int64_t result = claim_display(&display);
    if (result < 0) return result; 
    canvas = (Canvas){.width = display.width, .height = display.height}; 
    if (!(canvas.pixels = malloc(sizeof(uint32_t) * canvas.width * canvas.height))) return PuntNoMemory;
    markDirty(0, 0, canvas.width, canvas.height);
    return 0;
}

uint64_t screenWidth() { return canvas.width; }
uint64_t screenHeight() { return canvas.height; }