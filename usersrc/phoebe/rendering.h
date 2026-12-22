#pragma once
#include <stdint.h>

int64_t initRendering();

void prepareRender();
void drawRender();

uint64_t screenWidth(void);
uint64_t screenHeight(void);
