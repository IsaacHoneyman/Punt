#include "cpu/idt.hpp"
#include "drivers/frame_buffer.hpp"
#include "boot/limine.h"
#include "drivers/keyboard.hpp"
#include "drivers/pic.hpp"
#include "drivers/serial.hpp"
#include "cpu/x86.hpp"
#include "cpu/gdt.hpp"
#include <stddef.h>

// --- Limine requests ---

[[gnu::used, gnu::section(".limine_requests_start")]]
static volatile u64 limineRequestsStart[] = LIMINE_REQUESTS_START_MARKER;

// Protocol revision we speak; Limine zeroes [2] if supported
[[gnu::used, gnu::section(".limine_requests")]]
static volatile u64 limineBaseRevision[] = LIMINE_BASE_REVISION(4);

[[gnu::used, gnu::section(".limine_requests")]]
static volatile limine_framebuffer_request limineFbRequest = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID, .revision = 0, .response = nullptr};

[[gnu::used, gnu::section(".limine_requests_end")]]
static volatile u64 limineRequestsEnd[] = LIMINE_REQUESTS_END_MARKER;

void kernelTest(FrameBuffer& fb) {
    const char* msg = "Hey Phoebe Bear!";
    const u64 textW = 16 * 8 * 5; // chars * glyph width * scale
    u64 last = PIntervalTimer::getTick(), x = 0;
    const u32 bg = fb.makeColourH(0xFE4A49), fg = fb.makeColourH(0x2AB7CA), text = fb.makeColourH(0xE6E6EA);
    fb.clearScreen(bg);

    for (;;) {
        asm volatile("hlt"); // sleep until next interrupt (usally a tick)
        u64 now = PIntervalTimer::getTick();

        Keyboard::KeyEvent e;
        while (Keyboard::poll(e)) {
            serialWriteF("keypress: '", e.symbol, "', pressed: ", e.pressed, "\n");
        }

        if (now - last < 16) continue; // 60fps
        last = now;
        fb.drawRect(x, 400, x + 50, 450, bg); // erase old
        fb.drawString(msg, x, 200, bg, bg, 5);
        x = (x + 4) % (fb.width - textW); // wrap before the text leaves the screen
        fb.drawRect(x, 400, x + 50, 450, fg); // draw new
        fb.drawString(msg, x, 200, text, bg, 5);
    }
}

extern "C" void kmain() {
    if (!LIMINE_BASE_REVISION_SUPPORTED(limineBaseRevision))
        halt();

    serialInit(); // init serial (debug connection)
    GlobalDescriptorTable::init(); // init gdt (kernel/userspace boundaries)
    InterruptDescriptorTable::init(); // init idt (interrupt handling)
    PInterruptController::init(); // init hardware interrupts
    PIntervalTimer::init(1000); // init clock, 1 tick = 1ms

    if (!limineFbRequest.response ||
        limineFbRequest.response->framebuffer_count == 0)
        serialPanic("Framebuffer missing\n");

    FrameBuffer::init(limineFbRequest.response->framebuffers[0]);
    auto& fb = FrameBuffer::get();

    asm volatile("sti"); // enable interrupts

    kernelTest(fb);
}