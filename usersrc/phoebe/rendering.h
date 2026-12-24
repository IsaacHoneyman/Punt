#pragma once
#include "desktop.h"
#include <stdint.h>
#include <sprite.h>
#include <font.h>

int64_t initRendering();

void markDirty(int64_t x, int64_t y, int64_t w, int64_t h);
bool isDirty();
void prepareText(const Glyph* font, const char* text, int64_t x, int64_t y, colour col, bool shadow, uint8_t scale);
void prepareSprite(const Sprite* sprite, int64_t x, int64_t y, uint8_t scale);
void prepareRender();
void drawRender();

uint64_t screenWidth(void);
uint64_t screenHeight(void);
