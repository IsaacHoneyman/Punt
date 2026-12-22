#include "window.h"
#include "desktop.h"
#include "inter_process.h"
#include "punt.h"
#include "rendering.h"
#include "system_call_codes.h"
#include "unistd.h"
#include <stdint.h>

static constexpr uint64_t MIN_WINDOW_SIZE = 50;
static Window windows[MAX_WINDOW_COUNT];

static Window* ownedWindow(uint64_t id, uint64_t pid) {
    if (id >= MAX_WINDOW_COUNT || !windows[id].used || windows[id].ownerPid != pid) return NULL;
    return &windows[id];
}

static void forceCloseWindow(uint64_t id) {
    share_unmap(windows[id].shareId);
    windows[id] = (Window){0};
}

// --- Public ---

int64_t createWindow(PuntMessage msg, uint64_t* shareId) {
    uint64_t w = msg.data[0], h = msg.data[1];
    if (w < MIN_WINDOW_SIZE || h < MIN_WINDOW_SIZE) return PuntBadArguments;
    if (w > screenWidth() || h > screenHeight()) return PuntBadArguments;

    for (uint32_t i = 0; i < MAX_WINDOW_COUNT; ++i) {
        if (windows[i].used) continue;
        uint32_t* pixels;
        int64_t id = share_create(sizeof(uint32_t) * w * h, (void**)&pixels);
        if (id < 0) return id;

        int64_t granted = share_grant(id, msg.senderPid);
        if (granted < 0) {
            share_unmap(id);
            return granted;
        }

        windows[i] = (Window){.used = true, .w = w, .h = h, .ownerPid = msg.senderPid, 
            .x = 40 + i * 30, .y = 40 + i * 30, .shareId = id, .pixels = pixels};
        *shareId = id;
        return i;
    }

    return PuntTooMany;
}

bool presentWindow(uint64_t id, uint64_t pid) {
    Window* win = ownedWindow(id, pid);
    if (!win) return false;
    win->presented = true;
    return true;
}

Window* windowAt(uint64_t id) {
    if (id >= MAX_WINDOW_COUNT || !windows[id].used) return NULL;
    return &windows[id];
}

bool closeWindow(uint64_t id, uint64_t pid) {
    if (!ownedWindow(id, pid)) return false;
    forceCloseWindow(id);
    return true;
}

void closeWindowsOf(uint64_t pid) {
    for (uint32_t i = 0; i < MAX_WINDOW_COUNT; ++i)
        if (windows[i].used && windows[i].ownerPid == pid) forceCloseWindow(i);
}