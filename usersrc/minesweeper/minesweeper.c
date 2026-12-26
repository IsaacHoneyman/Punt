#include "draw.h"
#include "font.h"
#include "inter_process.h"
#include "sprite.h"
#include "system_call_codes.h"
#include <desktop.h>
#include <punt.h>
#include <stdint.h>
#include <stdlib.h>
#include <util.h>
#include <stdio.h>

static constexpr uint32_t CELL_SIZE = 32, CELL_COUNT = 16, MINE_COUNT = 40, INFO_SIZE = 40;
static constexpr uint8_t MINE = 1, OPEN = 2, FLAG = 4;

static constexpr colour CLOSED_COLOUR = 0x4A4478;
static constexpr colour CLOSED_LIGHT  = 0x7A72B8;
static constexpr colour CLOSED_DARK   = 0x2E2950;
static constexpr colour OPEN_COLOUR   = 0x1C1A2E;
static constexpr colour OPEN_LIGHT    = 0x2A2744;
static constexpr colour OPEN_DARK     = 0x12101F;
static constexpr colour HIT_COLOUR    = 0x8A2846;
static constexpr colour HIT_LIGHT     = 0xB84468;
static constexpr colour HIT_DARK      = 0x5C1830;
static constexpr colour STRIP_COLOUR  = 0x37335A;
static constexpr colour TEXT_COLOUR   = COLOUR_TEXT;
static constexpr colour NUMBER_COLOURS[9] = {
    OPEN_COLOUR,
    0x6CB4FF,
    0x6EE7A0,
    0xFF6B8B,
    0xB794FF,
    0xFFA25C,
    0x4FE0D8,
    0xFFE070,
    0xFFF1E6,
};

static uint8_t cells[CELL_COUNT][CELL_COUNT];
static uint32_t openCells = 0, flagsPlaced = 0;
static bool gameOver = false, gameWon = false;
static AppWindow window;

static uint8_t countMines(uint8_t x, uint8_t y) {
    uint8_t count = 0;
    for (int64_t ny = max(y - 1, 0); ny <= min(y + 1, CELL_COUNT - 1); ++ny)
        for (int64_t nx = max(x - 1, 0); nx <= min(x + 1, CELL_COUNT - 1); ++nx)
            if (cells[ny][nx] & MINE) ++count;
    return count;
}

static void drawCellBackground(uint32_t cx, uint32_t cy, colour standard, colour light, colour dark) {
    draw_rect(&window.canvas, cx, cy, CELL_SIZE, CELL_SIZE, dark);                
    draw_rect(&window.canvas, cx, cy, CELL_SIZE - 2, CELL_SIZE - 2, light);
    draw_rect(&window.canvas, cx + 2, cy + 2, CELL_SIZE - 4, CELL_SIZE - 4, standard);
}

static void drawGame() {
    for (uint8_t y = 0; y < CELL_COUNT; ++y) {
        for (uint8_t x = 0; x < CELL_COUNT; ++x) {
            uint32_t cx = x * CELL_SIZE, cy = y * CELL_SIZE;
            uint8_t cell = cells[y][x];
            if (gameOver && (cell & MINE)) {
                drawCellBackground(cx, cy, HIT_COLOUR, HIT_LIGHT, HIT_DARK);
                draw_sprite(&window.canvas, &MINE_SPRITE, cx, cy, 2);
            }
            else if (cell & OPEN) {
                uint8_t mineCount = countMines(x, y);
                drawCellBackground(cx, cy, OPEN_COLOUR, OPEN_LIGHT, OPEN_DARK);
                if (mineCount > 0) {
                char text[] = {'0' + mineCount, '\0'};
                    draw_text_centred(&window.canvas, EVANS_FONT, text,
                       cx + CELL_SIZE / 2, cy + CELL_SIZE / 2, NUMBER_COLOURS[mineCount], true, 2);
                }
            } 
            else {
                drawCellBackground(cx, cy, CLOSED_COLOUR, CLOSED_LIGHT, CLOSED_DARK);
                if (cell & FLAG) draw_sprite(&window.canvas, &FLAG_SPRITE, cx, cy, 2);
            }    
        }
    }
    draw_rect(&window.canvas, 0, CELL_COUNT * CELL_SIZE, CELL_COUNT * CELL_SIZE, INFO_SIZE, STRIP_COLOUR);
    draw_sprite(&window.canvas, &FLAG_SPRITE, 0, CELL_COUNT * CELL_SIZE, 2);
    char text[4];
    snprintf(text, sizeof(text), "%d", (int)MINE_COUNT - (int)flagsPlaced);
    draw_text(&window.canvas, EVANS_FONT, text, CELL_SIZE + 4, CELL_COUNT * CELL_SIZE + 4, TEXT_COLOUR, true, 2);
    draw_sprite(&window.canvas, &RESTART_SPRITE, (CELL_COUNT - 1) * CELL_SIZE, CELL_COUNT * CELL_SIZE, 2);
    
    if (gameWon) draw_text_centred(&window.canvas, EVANS_FONT, "Game Won!", 
        (CELL_COUNT * CELL_SIZE) / 2, (CELL_COUNT * CELL_SIZE) / 2, TEXT_COLOUR, true, 4);
    else if (gameOver) draw_text_centred(&window.canvas, EVANS_FONT, "Game Lost!", 
        (CELL_COUNT * CELL_SIZE) / 2, (CELL_COUNT * CELL_SIZE) / 2, TEXT_COLOUR, true, 4);

    present_window(&window);
}

static void generateMines(uint8_t sx, uint8_t sy) {
    int toPlace = MINE_COUNT;
    srand(uptime_ms());

    while (toPlace > 0) {
        uint8_t x = rand() % CELL_COUNT, y = rand() % CELL_COUNT;
        if ((cells[y][x] & MINE) || (abs(x - sx) <= 1 && abs(y - sy) <= 1)) continue;
        cells[y][x] |= MINE;
        --toPlace;
    }
}

static void setupGame() {
    for (uint8_t y = 0; y < CELL_COUNT; ++y)
        for (uint8_t x = 0; x < CELL_COUNT; ++x)
            cells[y][x] = 0;

    gameOver = gameWon = false;
    openCells = flagsPlaced = 0;

    drawGame();
}

static void openCell(uint8_t x, uint8_t y) {
    if (cells[y][x] & (OPEN | FLAG)) return;
    if (openCells == 0) generateMines(x, y);

    cells[y][x] |= OPEN;
    if (cells[y][x] & MINE) gameOver = true;
    else if (++openCells == CELL_COUNT * CELL_COUNT - MINE_COUNT) gameWon = true;

    if (countMines(x, y) > 0) return;

    for (int64_t ny = max(y - 1, 0); ny <= min(y + 1, CELL_COUNT - 1); ++ny)
        for (int64_t nx = max(x - 1, 0); nx <= min(x + 1, CELL_COUNT - 1); ++nx)
            if (!(cells[ny][nx] & OPEN)) openCell(nx, ny);

    return;
}

static void toggleFlag(uint8_t x, uint8_t y) {
    if (!(cells[y][x] & OPEN)) {
        flagsPlaced = (cells[y][x] & FLAG) ? flagsPlaced - 1 : flagsPlaced + 1;
        cells[y][x] ^= FLAG;
    }
    drawGame();
}

int main(void) {
    if (!init_app()) return PuntScaredAndAlone;
    
    int64_t result = 0;
    if ((result = create_window(&window, 
        CELL_COUNT * CELL_SIZE, CELL_COUNT * CELL_SIZE + INFO_SIZE, "Minesweeper")) < 0) return result;
    
    setupGame();

    PuntMessage msg;
    for (;;) {
        result = wait_event(&msg, 1000);
        if (result == PuntTimeout) continue; 
        if (result < 0) return result;

        switch (msg.type) {
            case TerminateWindow: 
                return PuntNoError;
            case MouseEvent:
                uint64_t pressed = MOUSE_PRESSED(msg.data[2]);
                if (msg.data[1] >= CELL_COUNT * CELL_SIZE) {
                    if ((pressed & PUNT_MOUSE_LEFT) && msg.data[0] >= (CELL_COUNT - 1) * CELL_SIZE)
                        setupGame();
                    break;
                }
                                
                if (gameOver || gameWon) break;

                if (MOUSE_PRESSED(msg.data[2]) & PUNT_MOUSE_LEFT) {
                    openCell(msg.data[0] / CELL_SIZE, msg.data[1] / CELL_SIZE);
                    drawGame(); 
                }
                if (MOUSE_PRESSED(msg.data[2]) & PUNT_MOUSE_RIGHT)
                    toggleFlag(msg.data[0] / CELL_SIZE, msg.data[1] / CELL_SIZE);
                break;

        }
    }

    return PuntNoError;
}