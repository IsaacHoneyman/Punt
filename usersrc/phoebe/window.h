#pragma once
#include "cursor.h"
#include "inter_process.h"
#include <stdint.h>

static constexpr uint64_t MAX_WINDOW_COUNT = 32;
static constexpr int WINDOW_BORDER = 2, WINDOW_TITLE = 40; 
static constexpr int CONTROL_SIZE = 24, CONTROL_MARGIN = 8; 

typedef struct { int64_t x, y, w, h; } Rect;

typedef struct {
    uint64_t ownerPid;
    uint64_t shareId;
    uint64_t id;
    uint64_t closeAskedAt;
    uint32_t* pixels;
    int64_t w, h, x, y;
    int64_t viewW, viewH, oldX, oldY;
    bool used, presented, wantsMouse, maximised, canMaximise;
    char title[17]; // 1 extra for \0
} Window;

int64_t createWindow(PuntMessage msg, uint64_t* shareId);
void updateTitle(PuntMessage msg);
bool closeWindow(uint64_t id, uint64_t pid);
void closeWindowsOf(uint64_t pid);
bool presentWindow(uint64_t id, uint64_t pid);

Window* windowAt(uint64_t id);
Window* ownedWindowAt(uint64_t id, uint64_t pid);
Window* windowAtPriority(uint64_t id);
Window* focusedWindow();
int64_t windowUnder(Point p);
bool overCloseButton(const Window* w, Point p);
bool overMaximiseButton(const Window* w, Point p);
bool raiseWindow(uint64_t id);
void moveWindow(Window* w, int64_t x, int64_t y);
Rect imageArea(const Window* window);
void toggleMaximised(Window* window);




