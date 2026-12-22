#include "rendering.h"
#include "display.h"
#include "system_call_codes.h"
#include "bytes.h" // IWYU pragma: export
#include "desktop.h"
#include "window.h"
#include <punt.h>
#include <stdint.h>
#include <stdlib.h>

static uint32_t* buffer;
static uint64_t bufferSize;
static PuntDisplay display;

static void prepareWindow(Window* window) {
    for (uint32_t y = 0; y < window->h; ++y) 
        for (uint32_t x = 0; x < window->w; ++x) {
            if ((uint64_t)(x + window->x) >= display.width || (uint64_t)(y + window->y) >= display.height) continue;
            buffer[(window->y + y) * display.width + (window->x + x)] = window->pixels[y * window->w + x];
        }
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
            buffer[y * display.width + x] = COLOUR_PURPLE;

    Window* w;
    for (uint32_t i = 0; i < MAX_WINDOW_COUNT; ++i) {
        if (!(w = windowAt(i))) continue;
        prepareWindow(w);
    }
}

void drawRender() {
    for (uint64_t y = 0; y < display.height; ++y)
    memcpy((uint8_t*)(display.address) + y * display.pitch, 
    buffer + y * display.width, display.width * sizeof(uint32_t));
}

uint64_t screenWidth() { return display.width; }
uint64_t screenHeight() { return display.height; }