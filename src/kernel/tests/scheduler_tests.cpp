#include "drivers/frame_buffer.hpp"
#include "cpu/x86.hpp"
#include "kernel/panic.hpp"
#include "kernel/tests/common.hpp"
#include "memory/heap.hpp"
#include "memory/memory_layout.hpp"
#include "memory/physical.hpp"
#include "scheduler/scheduler.hpp"
#include "scheduler/task.hpp"

namespace {

u64 shellRsp;
u64 switchCounter;
Task* switchTask;

void switchTestFn() {
    for (;;) {
        ++switchCounter;
        switchTo(&switchTask->rsp, shellRsp);
    }
}

void spawnTestFn() { Tests::info("Hello from task\n"); }

u64 animating;

void animate(u64 y, u32 hex) {
    constexpr u64 FRAMES = 400, SIZE = 16, STEP = 6, TICKS_PER_FRAME = 10; // ~4 s
    FrameBuffer& fb = FrameBuffer::get();
    colour bg = fb.makeColourH(0x121824); // console background
    colour fg = fb.makeColourH(hex);

    u64 oldX = 0;
    for (u64 f = 0; f < FRAMES; ++f) {
        u64 x = (f * STEP) % (fb.width - SIZE);
        fb.drawRect(oldX, y, oldX + SIZE, y + SIZE, bg);
        fb.drawRect(x, y, x + SIZE, y + SIZE, fg);
        oldX = x;
        Scheduler::sleep(TICKS_PER_FRAME);
    }
    fb.drawRect(oldX, y, oldX + SIZE, y + SIZE, bg);
    InterruptGuard g;
    --animating;
}

void taskTestA() { animate(FrameBuffer::get().height - 60, 0xEF4444); }
void taskTestB() { animate(FrameBuffer::get().height - 30, 0x3B82F6); }

u64 reapRuns;
void reapTaskFn() { ++reapRuns; }

} // namespace

void Tests::switchTest() {
    constexpr u64 SWITCHES = 5;
    constexpr u64 STACK_FRAMES = STACK_SIZE / PAGE_SIZE;
    auto fail = [](const char* what) { Panic::panic("switchtest: ", what); };

    u64 before = PhysicalMemory::getUsedFrames();
    u64 during;
    switchCounter = 0;
    {
        Task t{0, switchTestFn, TEST_VIRT + STACK_SLOT - STACK_SIZE};
        if (!t.stack.valid()) fail("stack construction failed");
        switchTask = &t;
        during = PhysicalMemory::getUsedFrames();

        for (u64 i = 0; i < SWITCHES; ++i) {
            switchTo(&shellRsp, t.rsp);
            if (switchCounter != i + 1) fail("counter wrong after a switch");
        }
    } // t is never resumed again, so its stack is freed here

    u64 after = PhysicalMemory::getUsedFrames();
    if (during - after != STACK_FRAMES) fail("stack frames not freed");
    if (after - before > 3) fail("frames leaked beyond page tables");

    info("switchtest: ", switchCounter, " round trips, PASS\n");
}

void Tests::spawnTest() {
    Scheduler::spawn(spawnTestFn);
    Scheduler::yield();
    info("Back in shell\n");
    info("spawntest: PASS\n");
}

void Tests::taskTest() {
    Task::Fn* const fns[] = {taskTestA, taskTestB};
    for (Task::Fn* fn : fns) {
        InterruptGuard g;
        if (!Scheduler::spawn(fn)) {
            respond("tasktest: spawn failed\n");
            return;
        }
        ++animating;
    }
    respond("tasktest: two tasks animating at the bottom; shell should stay usable\n");
}

void Tests::settle() {
    if (animating) {
        respond("waiting for tasktest to finish\n");
        while (animating) Scheduler::sleep(10);
    }
    for (u64 i = 0; i < 4; ++i) Scheduler::yield();
}

void Tests::reapTest() {
    constexpr u64 N = 8;
    auto fail = [](const char* what, u64 v) { Panic::panic("reaptest: ", what, " (", v, ")"); };

    for (u64 i = 0; i < 4; ++i) Scheduler::yield();

    u64 framesBefore = PhysicalMemory::getUsedFrames();
    u64 heapBefore = Heap::getHeapInfo().usedBytes;
    reapRuns = 0;

    for (u64 i = 0; i < N; ++i)
        if (!Scheduler::spawn(reapTaskFn)) fail("spawn failed", i);

    for (u64 i = 0; i < 2 * N + 2; ++i) Scheduler::yield();

    if (reapRuns != N) fail("not every task ran", reapRuns);

    u64 heapAfter = Heap::getHeapInfo().usedBytes;
    if (heapAfter != heapBefore) fail("heap not freed: usedBytes now", heapAfter);

    u64 framesAfter = PhysicalMemory::getUsedFrames();
    if (framesAfter > framesBefore + 3) fail("frames not freed: extra frames", framesAfter - framesBefore);

    info("reaptest: ", N, " tasks ran and were freed, PASS\n");
}
