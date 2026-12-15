#include "cpu/x86.hpp"
#include "drivers/frame_buffer.hpp"
#include "kernel/console/cursor.hpp"
#include "kernel/console/kernel_console.hpp"
#include "kernel/panic.hpp"
#include "kernel/tests/common.hpp"

namespace {

constexpr u64 WIDTH = 8, HEIGHT = 12; // the arrow's size in cursor.cpp
constexpr i32 FAR = 1'000'000;        // further than any screen, so a move clamps to the edge

struct Patch {
    colour pixels[HEIGHT][WIDTH];
};

// The pixels of the arrow-sized box at (x, y); pixels past the screen edge read as 0
Patch read(u64 x, u64 y) {
    FrameBuffer& fb = FrameBuffer::get();
    Patch p{};
    for (u64 row{0}; row < HEIGHT; ++row)
        for (u64 col{0}; col < WIDTH; ++col) p.pixels[row][col] = fb.readPixel(x + col, y + row);
    return p;
}

bool same(const Patch& a, const Patch& b) {
    for (u64 row{0}; row < HEIGHT; ++row)
        for (u64 col{0}; col < WIDTH; ++col)
            if (a.pixels[row][col] != b.pixels[row][col]) return false;
    return true;
}

// The arrow's tip and left edge are outline pixels, so the cursor is showing at (x, y) if both are black
bool shownAt(u64 x, u64 y) {
    FrameBuffer& fb = FrameBuffer::get();
    colour black = fb.makeColourH(0x000000);
    return fb.readPixel(x, y) == black && fb.readPixel(x, y + 5) == black;
}

} // namespace

void Tests::cursorTest() {
    auto fail = [](const char* what) { Panic::panic("cursortest: ", what); };
    FrameBuffer& fb = FrameBuffer::get();
    const u64 right = fb.width - 1, bottom = fb.height - 1;

    {
        InterruptGuard g; // the cursor task can't move it mid-check
        Cursor::move(-FAR, -FAR);
        if (!shownAt(0, 0)) fail("cursor not drawn after moving to the top-left corner");

        Cursor::hide();
        Patch under = read(0, 0);
        Cursor::hide(); // a second hide must not paint anything
        if (!same(under, read(0, 0))) fail("second hide changed the screen");
        Cursor::show();
        if (same(under, read(0, 0))) fail("show drew nothing");
        Cursor::show(); // a second show must not save the arrow as the background
        Cursor::hide();
        if (!same(under, read(0, 0))) fail("show then hide didn't restore the screen (top-left)");
        Cursor::show();

        Cursor::move(FAR, FAR);
        if (!same(under, read(0, 0))) fail("moving away left the arrow behind");
        // only the arrow's tip fits on screen at the corner, and the tip is an outline pixel
        if (fb.readPixel(right, bottom) != fb.makeColourH(0x000000)) fail("cursor not clamped to the bottom-right corner");
        Cursor::hide();
        Patch corner = read(right, bottom);
        Cursor::show();
        Cursor::hide();
        if (!same(corner, read(right, bottom))) fail("show then hide didn't restore the screen (bottom-right)");
        Cursor::show();

        Cursor::move(-FAR, -FAR);
    }

    // anything the console writes must leave the cursor showing afterwards, including a newline
    respond("cursortest: checking the cursor survives console output\n");
    if (!shownAt(0, 0)) fail("cursor hidden after the console wrote a newline");
    KernelConsole::write('x');
    KernelConsole::write('\n');
    if (!shownAt(0, 0)) fail("cursor hidden after the console wrote a newline");

    Cursor::move(static_cast<i32>(fb.width / 2), static_cast<i32>(fb.height / 2)); // back to the middle
    info("cursortest: draws, restores, clamps at both corners and survives console output, PASS\n");
}
