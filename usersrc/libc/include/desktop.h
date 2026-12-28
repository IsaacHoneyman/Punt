#pragma once
#include "draw.h"
#include "inter_process.h"
#include <stdint.h>

#define DISPLAY_IPC_CODES 0x9000
#define MOUSE_PRESSED(buttons) ((buttons) >> 8)

typedef enum {
    CreateWindow    = DISPLAY_IPC_CODES + 1,  // App -> Comp [Width, Height, Title, Title]
    CreatedWindow   = DISPLAY_IPC_CODES + 2,  // Comp -> App [Window ID / Error, Share ID, Unused, Unused]
    PresentWindow   = DISPLAY_IPC_CODES + 3,  // App -> Comp [Window ID, Unused, Unused, Unused]
    PresentedWindow = DISPLAY_IPC_CODES + 4,  // Comp -> App [Window ID, Unused, Unused, Unused]
    CloseWindow     = DISPLAY_IPC_CODES + 5,  // App -> Comp [Window ID, Unused, Unused, Unused]
    TerminateWindow = DISPLAY_IPC_CODES + 6,  // Comp -> App [Window ID, Unused, Unused, Unused]
    KeyEvent        = DISPLAY_IPC_CODES + 7,  // Comp -> App [Key, Symbol, Pressed, Modifiers]
    MouseEvent      = DISPLAY_IPC_CODES + 8,  // Comp -> App [X, Y, New << 8 | Held, WindowID] 
    SetWindowTitle  = DISPLAY_IPC_CODES + 9,  // App -> Comp [Window ID, Unused, Title, Title]
    CaptureMouse    = DISPLAY_IPC_CODES + 10, // App -> Comp [Window ID, On, Unused, Unused]
    MouseMove       = DISPLAY_IPC_CODES + 11, // Comp -> App [DX, DY, Buttons, WindowID]
    AllowMaximise   = DISPLAY_IPC_CODES + 12, // App -> Comp [Window ID, On, Unused, Unused]
} DesktopMessage;

typedef struct {
    uint64_t id;
    uint64_t shareId;
    Canvas canvas;
} AppWindow;

// to implement
bool init_app();
int64_t create_window(AppWindow* window, uint64_t width, uint64_t height, const char* title);
int64_t present_window(AppWindow* window);
int64_t set_window_title(AppWindow* window, const char* title);
void close_window(AppWindow* window);

int64_t allow_window_maximise(AppWindow* window, bool on);
int64_t capture_mouse(AppWindow* window, bool on);

int64_t wait_event(PuntMessage* msg, uint64_t ms);
