#include "boot/module.hpp"
#include "cpu/fpu.hpp"
#include "cpu/idt.hpp"
#include "drivers/frame_buffer.hpp"
#include "boot/limine/limine.h"
#include "drivers/mouse.hpp"
#include "filesystem/initrd.hpp"
#include "kernel/console/cursor.hpp"
#include "kernel/console/kernel_console.hpp"
#include "kernel/console/shell.hpp"
#include "drivers/pic.hpp"
#include "drivers/serial.hpp"
#include "cpu/x86.hpp"
#include "cpu/gdt.hpp"
#include "kernel/panic.hpp"
#include "memory/heap.hpp"
#include "memory/hhdm.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "scheduler/scheduler.hpp"
#include "user/system_call.hpp"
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

[[gnu::used, gnu::section(".limine_requests")]]
static volatile limine_memmap_request limineMemmapRequest = { 
    .id = LIMINE_MEMMAP_REQUEST_ID, .revision = 0, .response = nullptr };

[[gnu::used, gnu::section(".limine_requests")]]
static volatile limine_hhdm_request limineHhdmRequest = { // higher half direct map: all physical RAM mapped at virt = phys + offset
    .id = LIMINE_HHDM_REQUEST_ID, .revision = 0, .response = nullptr };

[[gnu::used, gnu::section(".limine_requests")]]
static volatile limine_executable_address_request limineEaRequest = {
    .id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID, .revision = 0, .response = nullptr };

[[gnu::used, gnu::section(".limine_requests")]]
static volatile limine_module_request limineModuleRequest = {
    .id = LIMINE_MODULE_REQUEST_ID, .revision = 0, .response = nullptr,
    .internal_module_count = 0, .internal_modules = nullptr };

[[gnu::used, gnu::section(".limine_requests_end")]]
static volatile u64 limineRequestsEnd[] = LIMINE_REQUESTS_END_MARKER;

extern "C" void kmain() {
    if (!LIMINE_BASE_REVISION_SUPPORTED(limineBaseRevision))
        halt();

    Serial::init(); // init serial (debug connection)
    GlobalDescriptorTable::init(); // init gdt (kernel/userspace boundaries)
    InterruptDescriptorTable::init(); // init idt (interrupt handling)
    FloatingPointUnit::init();
    PInterruptController::init(); // init hardware interrupts
    PIntervalTimer::init(1000); // init clock, 1 tick = 1ms
    Mouse::init();

    if (!limineFbRequest.response || limineFbRequest.response->framebuffer_count == 0)
        Panic::panic("Framebuffer missing");

    if (!limineMemmapRequest.response) Panic::panic("Memory map missing");
    if (!limineHhdmRequest.response) Panic::panic("Higher half direct map missing");
    if (!limineEaRequest.response) Panic::panic("Executable address missing");

    FrameBuffer::init(limineFbRequest.response->framebuffers[0]);
    KernelConsole::init(); // run debug console
    Cursor::init();

    Memory::hhdmOffset = limineHhdmRequest.response->offset;
    PhysicalMemory::init(limineMemmapRequest.response);
    Paging::init(limineEaRequest.response, limineMemmapRequest.response);
    Heap::init();
    Scheduler::init();
    Scheduler::spawn(Cursor::run);
    Paging::sealKernelHalf(); // no more pt4 kernel entries 

    SystemCall::init();
    Module::init(limineModuleRequest.response);
    Initrd::init();

    asm volatile("sti");
    
    KernelCommand::run();

    halt();
}