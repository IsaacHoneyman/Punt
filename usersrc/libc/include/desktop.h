#pragma once
#include <stdint.h>

#define DISPLAY_IPC_CODES 0x9000

typedef enum {
    Introduction    = DISPLAY_IPC_CODES,     // Comp -> App [Compositor PID, Unused, Unused, Unused]
    CreateWindow    = DISPLAY_IPC_CODES + 1, // App -> Comp [Width, Height, Unused, Unused]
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

#define COLOUR_BLACK      0x00000000u
#define COLOUR_WHITE      0x00FFFFFFu
#define COLOUR_LIGHT_GREY 0x00F3F4F6u
#define COLOUR_GREY       0x009CA3AFu
#define COLOUR_DARK_GREY  0x00374151u
#define COLOUR_NIGHT      0x00111827u
#define COLOUR_RED        0x00EF4444u
#define COLOUR_ORANGE     0x00F97316u
#define COLOUR_YELLOW     0x00EAB308u
#define COLOUR_GREEN      0x0022C55Eu
#define COLOUR_TEAL       0x0014B8A6u
#define COLOUR_CYAN       0x0006B6D4u
#define COLOUR_BLUE       0x003B82F6u
#define COLOUR_INDIGO     0x006366F1u
#define COLOUR_PURPLE     0x00A855F7u
#define COLOUR_PINK       0x00EC4899u