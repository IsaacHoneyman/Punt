#pragma once
#include <stdint.h>

#define PUNT_FOREVER UINT64_MAX
#define PUNT_IPC_CODES 0x10000 // inclusive

#define PUNT_MOD_SHIFT 1
#define PUNT_MOD_CTRL  2
#define PUNT_MOD_ALT   4

#define PUNT_MOUSE_LEFT   1
#define PUNT_MOUSE_RIGHT  2
#define PUNT_MOUSE_MIDDLE 4

typedef enum {
    PuntChildExited = PUNT_IPC_CODES,     // [Child PID, Child Exit Code, Unused, Unused]
    PuntKeyEvent    = PUNT_IPC_CODES + 1, // [Key, Symbol, Pressed, Modifiers]
    PuntMouseEvent  = PUNT_IPC_CODES + 2  // [DX, DY, Buttons, Unused]
} PuntIPC;

typedef struct PuntMessage { // tag for forward decls
    uint64_t senderPid;
    uint64_t type;
    uint64_t data[4];

} PuntMessage;