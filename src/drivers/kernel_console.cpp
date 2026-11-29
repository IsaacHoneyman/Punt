#include "kernel_console.hpp"
#include "cpu/x86.hpp"
#include "drivers/font.hpp"
#include "drivers/frame_buffer.hpp"
#include "drivers/keyboard.hpp"
#include "drivers/pic.hpp"
#include "lib/mem.hpp"
#include "lib/string.hpp"
#include "lib/types.hpp"
#include "lib/util.hpp"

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

void run() {
    for (;;) { // for each command
        char line[128];
        getInput(line);

        char* cmd = skipSpaces(line);
        char* args = skipSpaces(splitWord(cmd));
        size_t argsLen = strLen(args);

        if (strEq(cmd, "help") && !argsLen) {
            KernelConsole::write(
                "help       display this command menu\n"
                "echo <arg> print <arg> to the console\n"
                "clear      clear the screen and reset the cursor\n"
                "uptime     current uptime\n"
                "int3       run a breakpoint\n"
                "pagefault  intentional pagefault\n"
                "reboot     restart the CPU, (kills a VM)\n"
                "sleep <ms> sleep for given milliseconds\n"
                "keys       logs key presses until escape is pressed",
                true);
        }
        else if (strEq(cmd, "echo")) KernelConsole::write(args, true);
        else if (strEq(cmd, "clear") && !argsLen) KernelConsole::clear();
        else if (strEq(cmd, "uptime")) {
            u64 ms = PIntervalTimer::getTick();
            writeF(ms / 60'000, "m ", (ms / 1000) % 60, "s\n");
        }
        else if (strEq(cmd, "int3") && !argsLen) asm volatile("int3");
        else if (strEq(cmd, "pagefault") && !argsLen) (void)*reinterpret_cast<volatile u64*>(0xdead0000);
        else if (strEq(cmd, "reboot")) {
            while (inByte(0x64) & 0x02) {}   
            outByte(0x64, 0xFE);
            halt();
        }
        else if (strEq(cmd, "sleep")) {
            u64 ms;
            if (!parseU64(args, ms)) { write("Usage: sleep <ms>\n", true); }
            else { 
                u64 time = PIntervalTimer::getTick();
                while (true) {
                    asm volatile("hlt");
                    if (PIntervalTimer::getTick() - time > ms) break;
                }                
            }
        }
        else if (strEq(cmd, "keys") && !argsLen) {
            write("Logging keys, press Esc to stop\n", true);
            for (bool done = false; !done;) {
                Keyboard::KeyEvent e;
                while (Keyboard::poll(e)) {
                    if (e.key == Keyboard::Key::Escape && e.pressed) { done = true; break; }
                    KernelConsole::writeF(Hex{static_cast<u8>(e.key), 2}, e.pressed ? " down " : " up   ",
                           "'", e.symbol >= ' ' ? e.symbol : ' ', "'", // control chars (\n, \b, \t) shown as blank
                           e.shift ? " shift" : "", e.ctrl ? " ctrl" : "", e.alt ? " alt" : "", "\n");
                }
                if (!done) asm volatile("hlt");
            }
        }
        else {
            KernelConsole::write("Unknown command, type help for list", true);
        }
    }
}

void runPanic() {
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
    fb->clearScreen(c.background);
    c.x = 0;
    c.y = 0;
}

void write(char ch, bool accent) {
    if (c.x >= c.width || ch == '\n') {
        c.newLine();
        if (ch == '\n')
            return;
    }

    fb->drawChar(ch, c.x * CELL_WIDTH, c.y * CELL_HEIGHT, 
        accent ? c.textAccent : c.text, c.background, CONSOLE_SCALE);
    ++c.x;
}

void write(const char* s, bool accent) {
    for (; *s; ++s)
        write(*s, accent);
}

void getInput(char (&out)[128]) {
    if (c.x != 0) c.newLine();
    KernelConsole::write("> ");
    u64 len{0}, maxLen{min(127ul, c.width - 2)};
    for (;;) {
        Keyboard::KeyEvent e;
        while (Keyboard::poll(e)) {
            if (e.pressed && e.symbol) {
                if (e.key == Keyboard::Key::Backspace) {
                    if (len == 0) continue;
                    --len;
                    c.backspace();
                    continue;
                }
                if (e.key == Keyboard::Key::Enter) {
                    KernelConsole::write(e.symbol);
                    out[len] = '\0';
                    return;
                }

                if (len >= maxLen) continue;
                KernelConsole::write(e.symbol);
                out[len++] = e.symbol;
            }
        }
        asm volatile("hlt");
    }
}

} // KernelConsole