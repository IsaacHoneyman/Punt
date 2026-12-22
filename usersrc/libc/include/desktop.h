#pragma once

#define DISPLAY_IPC_CODES 0x9000

typedef enum {
    Introduction  = DISPLAY_IPC_CODES, // give process the compositor pid
    CreateWindow  = DISPLAY_IPC_CODES + 1, // w, h app -> comp
    WindowCreated = DISPLAY_IPC_CODES + 2, // comp -> app, window id, share id or error
    Present       = DISPLAY_IPC_CODES + 3, // app -> comp
    Presented     = DISPLAY_IPC_CODES + 4, // comp -> app
    CloseWindow   = DISPLAY_IPC_CODES + 5, // app -> comp
} DesktopMessage;