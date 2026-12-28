#pragma once
#include <stdint.h>

typedef struct {
    uint32_t width, height;
    uint32_t colour[15];
    const uint8_t* pixels;
} Sprite;

typedef struct {
    uint32_t width, height;
    uint32_t colour[255];
    const uint8_t* pixels;
} Sprite256;

extern const Sprite MINE_SPRITE;
extern const Sprite BACKGROUND_SPRITE;
extern const Sprite CROSS_SPRITE;
extern const Sprite TERMINAL_SPRITE;
extern const Sprite256 BACKGROUND_BLURRED_SPRITE;
extern const Sprite MAXIMISE_SPRITE;
extern const Sprite DOOM_SPRITE;
extern const Sprite FLAG_SPRITE;
extern const Sprite ARROW_SPRITE;
extern const Sprite RESTART_SPRITE;
