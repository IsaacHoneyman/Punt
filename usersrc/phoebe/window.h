#pragma once
#include "inter_process.h"
#include <stdint.h>

static constexpr uint64_t MAX_WINDOW_COUNT = 32;

typedef struct {
    uint64_t ownerPid;
    uint64_t shareId;
    uint32_t* pixels;
    int64_t w, h, x, y;
    bool used, presented;
} Window;

int64_t createWindow(PuntMessage msg, uint64_t* shareId);
bool presentWindow(uint64_t id, uint64_t pid);
Window* windowAt(uint64_t id);

bool closeWindow(uint64_t id, uint64_t pid);
void closeWindowsOf(uint64_t pid);