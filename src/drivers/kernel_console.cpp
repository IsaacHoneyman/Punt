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
#include "kernel/panic.hpp"
#include "memory/hhdm.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"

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

// Unused higher-half address for tests: not kernel image, not HHDM.
constexpr u64 TEST_VIRT = 0xffffc00000000000;

void run() {
    for (;;) { // for each command
        char line[128];
        getInput(line);

        char* cmd = String::skipChar(line);
        char* args = String::skipChar(String::split(cmd));
        size_t argsLen = String::len(args);

        if (String::equals(cmd, "help") && !argsLen) {
            write(
                "help       display this command menu\n"
                "echo <arg> print <arg> to the console\n"
                "clear      clear the screen and reset the cursor\n"
                "uptime     current uptime\n"
                "int3       run a breakpoint\n"
                "pagefault  intentional pagefault\n"
                "reboot     restart the CPU, (kills a VM)\n"
                "sleep <ms> sleep for given milliseconds\n"
                "keys       logs key presses until escape is pressed\n"
                "mem        physical memory information\n"
                "memtest    runs memory test\n"
                "mempanic   performs a double free (should panic)\n"
                "maptest    page table mapping test, should read 0xC0FFE\n"
                "unmaptest  check unmapping truly unmaps, should fault\n"
                "rotest     test data is read only, should fault\n"
                "nxtest     check non executable data can't be executed, should fault\n",
                true);
        }
        else if (String::equals(cmd, "echo")) write(args, true);
        else if (String::equals(cmd, "clear") && !argsLen) clear();
        else if (String::equals(cmd, "uptime")) {
            u64 ms = PIntervalTimer::getTick();
            writeF(ms / 60'000, "m ", (ms / 1000) % 60, "s\n");
        }
        else if (String::equals(cmd, "int3") && !argsLen) asm volatile("int3");
        else if (String::equals(cmd, "pagefault") && !argsLen) (void)*reinterpret_cast<volatile u64*>(0xdead0000);
        else if (String::equals(cmd, "reboot")) {
            while (inByte(0x64) & 0x02) {}   
            outByte(0x64, 0xFE);
            halt();
        }
        else if (String::equals(cmd, "sleep")) {
            u64 ms;
            if (!String::parse(args, ms)) { write("Usage: sleep <ms>\n", true); }
            else { 
                u64 time = PIntervalTimer::getTick();
                while (true) {
                    asm volatile("hlt");
                    if (PIntervalTimer::getTick() - time > ms) break;
                }                
            }
        }
        else if (String::equals(cmd, "keys") && !argsLen) {
            write("Logging keys, press Esc to stop\n", true);
            for (bool done = false; !done;) {
                Keyboard::KeyEvent e;
                while (Keyboard::poll(e)) {
                    if (e.key == Keyboard::Key::Escape && e.pressed) { done = true; break; }
                    writeF(Hex{static_cast<u8>(e.key), 2}, e.pressed ? " down " : " up   ",
                           "'", e.symbol >= ' ' ? e.symbol : ' ', "'", // control chars (\n, \b, \t) shown as blank
                           e.shift ? " shift" : "", e.ctrl ? " ctrl" : "", e.alt ? " alt" : "", "\n");
                }
                if (!done) asm volatile("hlt");
            }
        }
        else if (String::equals(cmd, "mem") && !argsLen) {
            u64 used{PhysicalMemory::getUsedFrames()}, total{PhysicalMemory::getTotalFrames()};
            writeF("used ", used * 4, " KiB / ", total * 4, " KiB ", (used * 100) / total, "%\n");
        }
        else if (String::equals(cmd, "memtest") && !argsLen) {
            auto report = [](const char* stage) {
                u64 used{PhysicalMemory::getUsedFrames()}, total{PhysicalMemory::getTotalFrames()};
                writeF(stage, "used ", used * 4, " KiB / ", total * 4, " KiB ", used * 100 / total, "%\n");
            };

            u64 before{PhysicalMemory::getUsedFrames()};
            u64 target{PhysicalMemory::getTotalFrames() - before}; // frames we expect to get
            u64 prevFrame{0}, count{0};

            report("start       ");
            while (u64 frame = PhysicalMemory::allocFrame()) {
                u64* p = Memory::toVirtual<u64>(frame);
                p[0] = prevFrame;
                p[1] = frame;
                prevFrame = frame;
                if (++count == target / 2) report("half full   ");
            }
            report("full        ");

            u64 freed{0};
            for (u64 frame = prevFrame; frame;) {
                u64* p = Memory::toVirtual<u64>(frame);
                if (p[1] != frame) // someone else wrote to this frame: handed out twice?
                    Panic::panic("memtest: frame ", Hex{frame, 16}, " holds ", Hex{p[1], 16});
                u64 next = p[0]; // read the link before freeing
                PhysicalMemory::freeFrame(frame);
                frame = next;
                if (++freed == count / 2) report("half freed  ");
            }
            report("end         ");

            bool pass = count == target && freed == count && PhysicalMemory::getUsedFrames() == before;
            writeF(count, " frames allocated, ", freed, " freed: ", pass ? "PASS" : "FAIL", "\n");
        }
        else if (String::equals(cmd, "mempanic") && !argsLen) {
            u64 frame = PhysicalMemory::allocFrame();
            PhysicalMemory::freeFrame(frame);
            PhysicalMemory::freeFrame(frame);            
        }
        else if (String::equals(cmd, "maptest") && !argsLen) {
            u64 frame = PhysicalMemory::allocFrame();
            if (!Paging::map(Paging::getKernelPt4(), TEST_VIRT, frame, Paging::READ_WRITE | Paging::NO_EXECUTE))
                write("map failed\n", true);
            else {
                *reinterpret_cast<volatile u64*>(TEST_VIRT) = 0xC0FFEE;        
                u64 back = *Memory::toVirtual<volatile u64>(frame);             
                writeF("frame ", Hex{frame, 16}, " translate ",
                Hex{Paging::translate(Paging::getKernelPt4(), TEST_VIRT), 16}, " read back ", Hex{back}, "\n");
                PhysicalMemory::freeFrame(Paging::unmap(Paging::getKernelPt4(), TEST_VIRT));   
            }
        }
        else if (String::equals(cmd, "unmaptest") && !argsLen) {
            u64 frame = PhysicalMemory::allocFrame();
            (void)Paging::map(Paging::getKernelPt4(), TEST_VIRT, frame, Paging::READ_WRITE | Paging::NO_EXECUTE);
            *reinterpret_cast<volatile u64*>(TEST_VIRT) = 1; // tlb caches
            PhysicalMemory::freeFrame(Paging::unmap(Paging::getKernelPt4(), TEST_VIRT));
            (void)*reinterpret_cast<volatile u64*>(TEST_VIRT);          
            write("no fault: unmap/invlpg broken\n", true);
        }
        else if (String::equals(cmd, "rotest") && !argsLen) {
            static const u64 ro = 1;
            *const_cast<volatile u64*>(&ro) = 2;
            write("no fault: WP or .rodata flags broken\n", true);
        }
        else if (String::equals(cmd, "nxtest") && !argsLen) {
            static u8 code[] = {0xC3};                        // ret, in .data (NX)
            reinterpret_cast<void (*)()>(code)();
            write("no fault: NX broken (ret ran)\n", true);
        }
        else {
            write("Unknown command, type help for list", true);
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
    write("> ");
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
                    write(e.symbol);
                    out[len] = '\0';
                    return;
                }

                if (len >= maxLen) continue;
                write(e.symbol);
                out[len++] = e.symbol;
            }
        }
        asm volatile("hlt");
    }
}

} // KernelConsole