#include "cpu/idt.hpp"
#include "drivers/frame_buffer.hpp"
#include "boot/limine.h"
#include "drivers/kernel_console.hpp"
#include "drivers/pic.hpp"
#include "drivers/serial.hpp"
#include "cpu/x86.hpp"
#include "cpu/gdt.hpp"
#include "kernel/panic.hpp"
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

extern "C" void kmain() {
    if (!LIMINE_BASE_REVISION_SUPPORTED(limineBaseRevision))
        halt();

    serialInit(); // init serial (debug connection)
    GlobalDescriptorTable::init(); // init gdt (kernel/userspace boundaries)
    InterruptDescriptorTable::init(); // init idt (interrupt handling)
    PInterruptController::init(); // init hardware interrupts
    PIntervalTimer::init(1000); // init clock, 1 tick = 1ms

    if (!limineFbRequest.response || limineFbRequest.response->framebuffer_count == 0)
        Panic::panic("Framebuffer missing");

    FrameBuffer::init(limineFbRequest.response->framebuffers[0]);
    KernelConsole::init(); // run debug console

    asm volatile("sti");
    
    KernelConsole::run();

    halt();
}