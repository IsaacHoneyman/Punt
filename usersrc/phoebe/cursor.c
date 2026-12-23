#include "cursor.h"
#include "rendering.h"
#include "sprite.h"
#include <util.h>

static Point cursor;

void initCursor() {
    cursor = (Point){.x = screenWidth() / 2, .y = screenHeight() / 2};
}

void moveCursor(int64_t dx, int64_t dy) {
    markDirty(cursor.x, cursor.y, ARROW_SPRITE.width, ARROW_SPRITE.height);
    cursor.x = clamp(cursor.x + dx, 0, screenWidth() - 1);
    cursor.y = clamp(cursor.y + dy, 0, screenHeight() - 1);
    markDirty(cursor.x, cursor.y, ARROW_SPRITE.width, ARROW_SPRITE.height);
}

Point getCursorPosition() {
    return cursor;
}