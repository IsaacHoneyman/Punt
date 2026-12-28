#include "dock.h"
#include "cursor.h"
#include "draw.h"
#include "rendering.h"
#include <sprite.h>
#include <stdint.h>

typedef struct {
    const char* command;
    const Sprite* sprite;
} DockItem;

static const DockItem DOCK_ITEMS[] = {
    {"terminal.elf", &TERMINAL_SPRITE},
    {"minesweeper.elf", &MINE_SPRITE},
    {"doom.elf", &DOOM_SPRITE},
};
static constexpr uint32_t ITEM_COUNT = sizeof(DOCK_ITEMS) / sizeof(DockItem);

static Point iconPosition(int64_t i) {
    int64_t width = ITEM_COUNT * 64 + (ITEM_COUNT - 1) * 8;
    return (Point){((int64_t)screenWidth() - width) / 2 + i * 72,
                   (int64_t)screenHeight() - 72};
}

void drawDock(Canvas *canvas) {
    for (uint32_t i = 0; i < ITEM_COUNT; ++i) {
        const Point ic = iconPosition(i);
        draw_rect(canvas, ic.x, ic.y, 64, 64, WINDOW_EDGE);
        draw_rect(canvas, ic.x + 2, ic.y + 2, 60, 60, TITLE_BAR);
        draw_sprite(canvas, DOCK_ITEMS[i].sprite, ic.x + 8, ic.y + 8, 3);        
    }
}

const char* dockCommandAt(Point p) {
    for (uint32_t i = 0; i < ITEM_COUNT; ++i) {
        const Point ic = iconPosition(i);
        if (p.x >= ic.x && p.y >= ic.y && p.x < ic.x + 64 && p.y < ic.y + 64)
            return DOCK_ITEMS[i].command;
    }
    return nullptr;
}

