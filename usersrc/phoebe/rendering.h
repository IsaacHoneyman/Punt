#pragma once
#include <stdint.h>
#include <sprite.h>

int64_t initRendering();

void markDirty(int64_t x, int64_t y, int64_t w, int64_t h);
bool isDirty();
void prepareSprite(const Sprite* sprite, int64_t x, int64_t y);
void prepareRender();
void drawRender();

uint64_t screenWidth(void);
uint64_t screenHeight(void);
