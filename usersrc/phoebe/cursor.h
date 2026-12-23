#pragma once

#include <stdint.h>

typedef struct { int64_t x, y; } Point;

void initCursor();
void moveCursor(int64_t dx, int64_t dy);
Point getCursorPosition();
