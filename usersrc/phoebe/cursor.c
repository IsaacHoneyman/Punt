#include "cursor.h"
#include "rendering.h"
#include <util.h>

static Point cursor;

void initCursor() {
    cursor = (Point){.x = screenWidth() / 2, .y = screenHeight() / 2};
}

void moveCursor(int64_t dx, int64_t dy) {
    cursor.x = clamp(cursor.x + dx, 0, screenWidth() - 1);
    cursor.y = clamp(cursor.y + dy, 0, screenHeight() - 1);
}

Point getCursorPosition() {
    return cursor;
}