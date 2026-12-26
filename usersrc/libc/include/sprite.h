#pragma once
#include <stdint.h>

typedef struct {
    uint32_t width, height;
    uint32_t colour[15];
    const uint8_t* pixels;
} Sprite;

extern const Sprite MINE_SPRITE;
extern const Sprite BACKGROUND_SPRITE;
extern const Sprite CROSS_SPRITE;
extern const Sprite DOOM_SPRITE;
extern const Sprite FLAG_SPRITE;
extern const Sprite ARROW_SPRITE;
extern const Sprite RESTART_SPRITE;
