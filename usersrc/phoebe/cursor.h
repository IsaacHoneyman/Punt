#pragma once

#include <stdint.h>
static constexpr int CURSOR_WIDTH = 8, CURSOR_HEIGHT = 12;

typedef struct { int64_t x, y; } Point;

void initCursor();
void moveCursor(int64_t dx, int64_t dy);
Point getCursorPosition();
