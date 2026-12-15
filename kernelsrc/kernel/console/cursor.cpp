#include "kernel/console/cursor.hpp"
#include "cpu/x86.hpp"
#include "drivers/frame_buffer.hpp"
#include "drivers/mouse.hpp"
#include "lib/util.hpp"
#include "scheduler/scheduler.hpp"

namespace {

constexpr usize WIDTH{8}, HEIGHT{12};

enum class Pixel : u8 { Clear, Outline, Fill };

struct Shape {
    Pixel pixels[HEIGHT][WIDTH];
};

// '.' clear (the screen shows through), 'X' outline, 'o' fill
template <usize N>
consteval Shape shape(const char (&art)[N]) {
    static_assert(N == WIDTH * HEIGHT + 1, "cursor must be 12 rows of 8 characters");
    Shape s{};
    for (usize y = 0; y < HEIGHT; ++y) {
        for (usize x = 0; x < WIDTH; ++x) {
            char ch = art[y * WIDTH + x];
            if (ch == '.') s.pixels[y][x] = Pixel::Clear;
            else if (ch == 'X') s.pixels[y][x] = Pixel::Outline;
            else if (ch == 'o') s.pixels[y][x] = Pixel::Fill;
        }
    }
    return s;
}

constexpr Shape ARROW = shape(
    "X......."
    "XX......"
    "XoX....."
    "XooX...."
    "XoooX..."
    "XooooX.."
    "XoooooX."
    "XooooooX"
    "XoooXXXX"
    "XoXooX.."
    "XX.XooX."
    "....XX..");

i32 x, y;
bool visible;
colour saved[HEIGHT][WIDTH]; // what was on screen under the cursor

FrameBuffer* fb;
colour outline, fill;

void save() {
    for (u64 dy = 0; dy < HEIGHT; ++dy) {
        for (u64 dx = 0; dx < WIDTH; ++dx) {
            if (ARROW.pixels[dy][dx] == Pixel::Clear) continue;
            saved[dy][dx] = fb->readPixel(x + dx, y + dy);
        }
    }
}

void clear() {
    for (u64 dy = 0; dy < HEIGHT; ++dy) {
        for (u64 dx = 0; dx < WIDTH; ++dx) {
            if (ARROW.pixels[dy][dx] == Pixel::Clear) continue;
            fb->drawPixel(x + dx, y + dy, saved[dy][dx]);
        }
    }
}

void draw() {
    for (u64 dy = 0; dy < HEIGHT; ++dy) {
        for (u64 dx = 0; dx < WIDTH; ++dx) {
            if (ARROW.pixels[dy][dx] == Pixel::Clear) continue;
            fb->drawPixel(x + dx, y + dy, ARROW.pixels[dy][dx] == Pixel::Outline ? outline : fill);
        }
    }
}

} // namespace

void Cursor::init() {
    fb = &FrameBuffer::get();
    outline = fb->makeColourH(0x0);
    fill = fb->makeColourH(0xFFFFFF);
    x = fb->width / 2;
    y = fb->height / 2;
    show();
}

void Cursor::show() {
    if (visible) return;
    save();
    draw();
    visible = true;
}

void Cursor::hide() {
    if (!visible) return;
    clear();
    visible = false;
}

void Cursor::move(i32 dx, i32 dy) {
    InterruptGuard g; // no draw inbetween
    hide();
    x = clamp(x + dx, 0, (i32)fb->width - 1);
    y = clamp(y + dy, 0, (i32)fb->height - 1);
    show();
}

void Cursor::run() {
    Mouse::Event e;
    i32 dx, dy;
    for (;;) {
        dx = dy = 0;
        while (Mouse::poll(e)) { dx += e.dx; dy += e.dy; }
        if (dx || dy) move(dx, dy);
        Scheduler::sleep(5);
    }
}
