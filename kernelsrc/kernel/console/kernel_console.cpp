#include "kernel/console/kernel_console.hpp"
#include "cpu/x86.hpp"
#include "drivers/font.hpp"
#include "drivers/frame_buffer.hpp"
#include "drivers/keyboard.hpp"
#include "kernel/console/cursor.hpp"
#include "bytes.h" // IWYU pragma: export

#include "lib/types.hpp"
#include "lib/util.hpp"
#include "scheduler/scheduler.hpp"

namespace KernelConsole {
namespace {

constexpr u64 CONSOLE_SCALE = 2;
constexpr u64 CELL_WIDTH = Glyph::WIDTH * CONSOLE_SCALE;
constexpr u64 LINE_GAP = 2 * CONSOLE_SCALE; // blank font pixels between lines
constexpr u64 CELL_HEIGHT = Glyph::HEIGHT * CONSOLE_SCALE + LINE_GAP;

FrameBuffer* fb;

struct {
    u64 x, y;
    u64 width, height;
    colour background, text, textAccent;

    void newLine() {
        x = 0;

        if (y + 1 >= height) {
            u64 lineSize = fb->pitch * CELL_HEIGHT;
            memmove(fb->address, fb->address + lineSize, lineSize * (height - 1));
            fb->drawRect(0, y * CELL_HEIGHT, fb->width, (y + 1) * CELL_HEIGHT, background);
        } else
            ++y;
    }

    void backspace() {
        if (x == 0) return;
        --x;
        fb->drawRect(x * CELL_WIDTH, y * CELL_HEIGHT, (x + 1) * CELL_WIDTH, (y + 1) * CELL_HEIGHT, background);
    }

} c;

} // namespace

void runPanic() {
    fb->freeClaim(); // force free
    Cursor::hide();
    c.x = 0; c.y = 0;
    c.background = fb->makeColourH(0x7F1D1D);
    c.text = fb->makeColourH(0xFEF2F2);
    c.textAccent = fb->makeColourH(0xFDE047);
    fb->clearScreen(c.background);
}

bool ready() { return fb; }

void init() {
    fb = &FrameBuffer::get();
    c.width = fb->width / (CELL_WIDTH);
    c.height = fb->height / (CELL_HEIGHT);

    c.background = fb->makeColourH(0x121824);
    c.text = fb->makeColourH(0xF3F4F6);
    c.textAccent = fb->makeColourH(0xEAB308);
    fb->clearScreen(c.background);
}

void clear() {
    if (fb->claimed()) return;
    InterruptGuard g; // stops interrupts for the duration of the function
    Cursor::hide();
    fb->clearScreen(c.background);
    c.x = 0;
    c.y = 0;
    Cursor::show();
}

void write(char ch, bool accent) {
    if (fb->claimed()) return;

    InterruptGuard g; // stops interrupts for the duration of the function
    Cursor::hide();
    if (c.x >= c.width || ch == '\n') {
        c.newLine();
        if (ch == '\n') {
            Cursor::show();
            return;
        }
    }

    fb->drawChar(ch, c.x * CELL_WIDTH, c.y * CELL_HEIGHT, 
        accent ? c.textAccent : c.text, c.background, CONSOLE_SCALE);
    ++c.x;
    Cursor::show();
}

void write(const char* s, bool accent) {
    for (; *s; ++s)
        write(*s, accent);
}

void getInput(char (&out)[128]) {
    if (c.x != 0) c.newLine();
    write("> ");
    readLine(out, min(128ul, c.width - 1), false);
}

u64 readLine(char *out, u64 max, bool newLine) {
    if (max < 2) return 0;

    u64 cur{0};
    for (;;) {
        Keyboard::Event e;
        while (Keyboard::poll(e)) {
            if (e.pressed && e.symbol) {
                if (e.key == Keyboard::Key::Backspace) { 
                    if (cur == 0) continue;
                    --cur; 
                    c.backspace(); 
                    continue;
                }
                
                if (e.key == Keyboard::Key::Enter) {
                    if (newLine) out[cur++] = '\n';
                    out[cur] = '\0';
                    write(e.symbol);
                    return cur;
                }

                if (cur >= max - (newLine ? 2 : 1)) continue;
                write(e.symbol);
                out[cur++] = e.symbol;
            }
        }
        Scheduler::sleep(1);
    }
}

} // KernelConsole