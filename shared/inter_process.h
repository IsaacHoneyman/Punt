#pragma once
#include <stdint.h>

#define PUNT_FOREVER UINT64_MAX
#define PUNT_IPC_CODES 0x10000 // inclusive

typedef enum {
    PuntChildExited = PUNT_IPC_CODES, // [Child PID, Child Exit Code, Unused, Unused]
} PuntIPC;

typedef struct PuntMessage { // tag for forward decls
    uint64_t senderPid;
    uint64_t type;
    uint64_t data[4];

} PuntMessage;