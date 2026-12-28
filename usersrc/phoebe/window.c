#include "window.h"
#include "inter_process.h"
#include "punt.h"
#include "rendering.h"
#include "system_call_codes.h"
#include "unistd.h"
#include "util.h"
#include <stdint.h>
#include <string.h>

static constexpr uint64_t MIN_WINDOW_SIZE = 50;
static Window windows[MAX_WINDOW_COUNT];
static uint8_t windowPriority[MAX_WINDOW_COUNT];
static uint8_t windowCount;

static void markWindow(const Window* w) {
    if (!w) return;
    markDirty(w->x - WINDOW_BORDER, w->y - WINDOW_TITLE - WINDOW_BORDER,
              w->viewW + 2 * WINDOW_BORDER, w->viewH + WINDOW_TITLE + 2 * WINDOW_BORDER);
}

static void forceCloseWindow(uint64_t id) {
    markWindow(&windows[id]);
    bool shift = false;
    for (uint8_t i = 0; i < windowCount; ++i) {
        if (shift) windowPriority[i - 1] = windowPriority[i];
        else if (windowPriority[i] == id) shift = true;
    }

    --windowCount;
    share_unmap(windows[id].shareId);
    windows[id] = (Window){0};
    markWindow(focusedWindow());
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

        int64_t roomX = max(1, (int64_t)screenWidth() - (int64_t)w - 40);
        int64_t roomY = max(1, (int64_t)screenHeight() - (int64_t)h - 60 - 80);
        windows[i] = (Window){.used = true, .w = w, .viewW = w, .viewH = h, .h = h, .id = i, .ownerPid = msg.senderPid, 
            .x = 40 + (i * 30) % roomX, .y = 60 + (i * 50) % roomY, .shareId = id, .pixels = pixels, .canMaximise = true};
        memcpy(windows[i].title, &msg.data[2], 16);
        *shareId = id;

        markWindow(focusedWindow());
        windowPriority[windowCount] = i;
        ++windowCount;
        markWindow(&windows[i]);
        return i;
    }

    return PuntTooMany;
}

void updateTitle(PuntMessage msg) {
    Window* w = ownedWindowAt(msg.data[0], msg.senderPid);
    if (!w) return;
    memcpy(w->title, &msg.data[2], 16);
    markWindow(w);
}

bool presentWindow(uint64_t id, uint64_t pid) {
    Window* win = ownedWindowAt(id, pid);
    if (!win) return false;
    win->presented = true;
    markDirty(win->x, win->y, win->viewW, win->viewH);
    return true;
}

Rect imageArea(const Window *w) {
    Rect r;
    if (w->viewW * w->h < w->viewH * w->w) { // width limiting factor
        r.w = w->viewW;
        r.h = w->viewW * w->h / w->w;
    }
    else {
        r.w = w->viewH * w->w / w->h;
        r.h = w->viewH;
    }

    r.x = w->x + (w->viewW - r.w) / 2;
    r.y = w->y + (w->viewH - r.h) / 2;
    return r;
}

Window* windowAt(uint64_t id) {
    if (id >= MAX_WINDOW_COUNT || !windows[id].used) return NULL;
    return &windows[id];
}

Window* ownedWindowAt(uint64_t id, uint64_t pid) {
    if (id >= MAX_WINDOW_COUNT || !windows[id].used || windows[id].ownerPid != pid) return NULL;
    return &windows[id];
}

Window* windowAtPriority(uint64_t id) {
    if (id >= windowCount) return NULL;
    return &windows[windowPriority[id]];
}

Window* focusedWindow() {
    if (windowCount == 0) return NULL;
    return &windows[windowPriority[windowCount - 1]];
}

int64_t windowUnder(Point p) {
    for (int8_t i = windowCount - 1; i >= 0; --i) {
        Window w = windows[windowPriority[i]];
        if (p.x >= w.x - WINDOW_BORDER && p.x < w.x + w.viewW + WINDOW_BORDER 
        &&  p.y >= w.y - WINDOW_BORDER - WINDOW_TITLE && p.y < w.y + w.viewH + WINDOW_BORDER) 
            return windowPriority[i];
    }  
    return -1;
}

bool overCloseButton(const Window* w, Point p) {
    int64_t left = w->x + w->viewW - CONTROL_MARGIN - CONTROL_SIZE;
    int64_t top = w->y - WINDOW_TITLE + CONTROL_MARGIN;
    return p.x >= left && p.x < left + CONTROL_SIZE && p.y >= top && p.y < top + CONTROL_SIZE;
}

bool overMaximiseButton(const Window* w, Point p) {
    if (!w->canMaximise) return false;
    int64_t left = w->x + w->viewW - 2 * (CONTROL_MARGIN + CONTROL_SIZE);
    int64_t top = w->y - WINDOW_TITLE + CONTROL_MARGIN;
    return p.x >= left && p.x < left + CONTROL_SIZE && p.y >= top && p.y < top + CONTROL_SIZE;
}

bool raiseWindow(uint64_t id) {
    if (id >= MAX_WINDOW_COUNT || !windows[id].used) return false;
    if (focusedWindow() == &windows[id]) return true;
    markWindow(focusedWindow());
    markWindow(&windows[id]);

    int shiftFrom = windowCount;
    for (uint8_t i = 0; i < windowCount; ++i) {
        if (i >= shiftFrom) windowPriority[i - 1] = windowPriority[i];
        else if (windowPriority[i] == id) { shiftFrom = i; }
    }
    windowPriority[windowCount - 1] = id;
    return true; 
}

void moveWindow(Window* w, int64_t x, int64_t y) {
    if (w->x == x && w->y == y) return;
    markWindow(w);
    w->x = x;
    w->y = y;
    markWindow(w);
}

bool closeWindow(uint64_t id, uint64_t pid) {
    if (!ownedWindowAt(id, pid)) return false;
    forceCloseWindow(id);
    return true;
}

void closeWindowsOf(uint64_t pid) {
    for (uint32_t i = 0; i < MAX_WINDOW_COUNT; ++i)
        if (windows[i].used && windows[i].ownerPid == pid) forceCloseWindow(i);
}

void toggleMaximised(Window *w) {
    markWindow(w);
    if (w->maximised) { // off
        w->x = w->oldX;
        w->y = w->oldY;
        w->viewW = w->w;
        w->viewH = w->h;
    }
    else { // on
        w->oldX = w->x;
        w->oldY = w->y;
        w->x = WINDOW_BORDER;
        w->y = WINDOW_TITLE + WINDOW_BORDER;
        w->viewW = screenWidth() - 2 * WINDOW_BORDER;
        w->viewH = screenHeight() - WINDOW_TITLE - 2 * WINDOW_BORDER;
    }
    w->maximised = !w->maximised;
    markWindow(w);
}