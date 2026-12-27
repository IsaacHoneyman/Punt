#pragma once
#include <stdint.h>
#include <sprite.h>
#include <font.h>
#include "draw.h"

static constexpr colour TITLE_BAR     = 0x1C1A2E;
static constexpr colour WINDOW_EDGE   = 0x37335A;

int64_t initRendering();

void markDirty(int64_t x, int64_t y, int64_t w, int64_t h);
bool isDirty();
void prepareRender(bool prepareCursor);
void drawRender();

uint64_t screenWidth(void);
uint64_t screenHeight(void);
