#pragma once
#include "font.h"
#include "sprite.h"
#include <stdint.h>

#define DISPLAY_IPC_CODES 0x9000

typedef enum {
    CreateWindow    = DISPLAY_IPC_CODES + 1, // App -> Comp [Width, Height, Title, Title]
    CreatedWindow   = DISPLAY_IPC_CODES + 2, // Comp -> App [Window ID / Error, Share ID, Unused, Unused]
    PresentWindow   = DISPLAY_IPC_CODES + 3, // App -> Comp [Window ID, Unused, Unused, Unused]
    PresentedWindow = DISPLAY_IPC_CODES + 4, // Comp -> App [Window ID, Unused, Unused, Unused]
    CloseWindow     = DISPLAY_IPC_CODES + 5, // App -> Comp [Window ID, Unused, Unused, Unused]
    TerminateWindow = DISPLAY_IPC_CODES + 6, // Comp -> App [Window ID, Unused, Unused, Unused]
    KeyEvent        = DISPLAY_IPC_CODES + 7, // Comp -> App [Key, Symbol, Pressed, Modifiers]
    MouseEvent      = DISPLAY_IPC_CODES + 8, // Comp -> App [X, Y, Buttons, WindowID] 
} DesktopMessage;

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
    uint64_t id;
    uint64_t shareId;
    uint64_t width, height;
    colour* pixels;
} AppWindow;

int64_t init_app(); // return this if != 0
int64_t create_window(AppWindow* window, uint64_t width, uint64_t height, const char* title);
int64_t window_present(AppWindow* window);
void window_close(AppWindow* window);
void draw_rect(AppWindow* window, int64_t x, int64_t y, int64_t w, int64_t h, colour col);
void draw_sprite(AppWindow* window, const Sprite* sprite, int64_t x, int64_t y, uint8_t scale);
void draw_text(AppWindow* window, const Glyph* font, const char* text, int64_t x, int64_t y, 
    colour col, bool shadow, uint8_t scale);
void draw_text_centred(AppWindow* window, const Glyph* font, const char* text, 
    int64_t x, int64_t y, colour col, bool shadow, uint8_t scale);
int64_t text_width(const Glyph* font, const char* text, uint8_t scale);