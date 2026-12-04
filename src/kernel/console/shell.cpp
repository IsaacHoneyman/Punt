#include "kernel/console/shell.hpp"
#include "cpu/gdt.hpp"
#include "cpu/x86.hpp"
#include "drivers/frame_buffer.hpp"
#include "kernel/console/kernel_console.hpp"
#include "drivers/keyboard.hpp"
#include "drivers/pic.hpp"
#include "kernel/panic.hpp"
#include "lib/bytes.hpp"
#include "memory/memory_layout.hpp"
#include "lib/string.hpp"
#include "memory/heap.hpp"
#include "memory/address_space.hpp"
#include "memory/hhdm.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "memory/stack.hpp"
#include "scheduler/scheduler.hpp"
#include "scheduler/task.hpp"

namespace {

constexpr char HELP_MESSAGE[] = 
    "help       display this command menu\n"
    "testhelp   display list of test commands\n"
    "echo <arg> print <arg> to the console\n"
    "clear      clear the screen and reset the cursor\n"
    "mem        physical memory information\n"
    "heap       heap information\n"
    "sched      scheduler information\n"
    "uptime     current uptime\n"
    "sleep <ms> sleep for given milliseconds\n"
    "reboot     restart the CPU, (kills a VM)\n";

constexpr char TEST_HELP_MESSAGE[] = 
    "int3       run a breakpoint\n"
    "keys       logs key presses until escape is pressed\n"
    "memtest    runs memory test\n"
    "maptest    page table mapping test, should read 0xC0FFEE\n"
    "heaptest   run heap test\n"
    "stacktest  run stack test\n"
    "astest     run address space test\n"
    "switchtest run switch test\n"
    "spawntest  run spawn test\n"
    "tasktest   two tasks animate while the shell runs\n"
    "reaptest   finished tasks get freed (run with no other tasks alive)\n"
    "usertest   user task runs in ring 3 and is preempted, then freed\n"
    "test       run all tests\n\n"
    
    "pagefault  intentional pagefault\n"
    "mempanic   performs a double free (should panic)\n"
    "unmaptest  check unmapping truly unmaps, should fault\n"
    "rotest     test data is read only, should fault\n"
    "nxtest     check non executable data can't be executed, should fault\n"
    "userhlt    hlt in ring 3, should #GP\n"
    "userkread  ring 3 reads kernel memory, should #PF\n";

constexpr char UNKNOWN_COMMAND_MESSAGE[] = "Unknown command: type help | testhelp for list of commands";

#define match(cmdName) String::equals(cmd, cmdName) && !argsLen 
#define matchAllowArgs(cmdName) String::equals(cmd, cmdName)
#define respond(response) KernelConsole::write(response, true)

// --- Normal Commands ---

void displayMem() {
    u64 used{PhysicalMemory::getUsedFrames()}, total{PhysicalMemory::getTotalFrames()};
    KernelConsole::writeFAccent("used ", used * 4, " KiB / ", total * 4, " KiB ", (used * 100) / total, "%\n");
}

void displayHeap() {
    Heap::Stats s = Heap::getHeapInfo();
    KernelConsole::writeFAccent(
        "used ", s.usedBytes >> 10, " KiB | free ", s.freeBytes >> 10, " KiB | blocks ", s.blockCount, " | size ", s.heapSize >> 10, " KiB\n");
}

void displayScheduler() {
    Scheduler::Stats s = Scheduler::getSchedulerInfo();
    KernelConsole::writeFAccent(
        "tasks ", s.taskCount, " | running ", s.runningCount, " | ready ", s.readyCount, " | sleeping ", s.sleepingCount, " | finished ", s.finishedCount, "\n");
}

void displayUptime() {
    u64 ms = PIntervalTimer::getTick();
    KernelConsole::writeFAccent(ms / 60'000, "m ", (ms / 1000) % 60, "s\n");
}

void sleep(const char *args) {
    u64 ms;
    if (!String::parse(args, ms)) { respond("Usage: sleep <ms>\n"); }
    else { 
        KernelConsole::writeFAccent("Sleeping for ", ms, "ms\n");
        Scheduler::sleep(ms);        
    }
}

void reboot() {
    while (inByte(0x64) & 0x02) {}   
    outByte(0x64, 0xFE);
    halt();
}

// -- Test Commands ---

void logKeys() {
    respond("Logging keys, press Esc to stop\n");
    for (bool done = false; !done;) {
        Keyboard::KeyEvent e;
        while (Keyboard::poll(e)) {
            if (e.key == Keyboard::Key::Escape && e.pressed) { done = true; break; }
            KernelConsole::writeFAccent(Hex{static_cast<u8>(e.key), 2}, e.pressed ? " down " : " up   ",
                "'", e.symbol >= ' ' ? e.symbol : ' ', "'", // control chars (\n, \b, \t) shown as blank
                e.shift ? " shift" : "", e.ctrl ? " ctrl" : "", e.alt ? " alt" : "", "\n");
        }
        if (!done) {
            Scheduler::sleep(1);
        }
    }
}

void memTest() {
    auto report = [](const char* stage) {
        u64 used{PhysicalMemory::getUsedFrames()}, total{PhysicalMemory::getTotalFrames()};
        KernelConsole::writeFAccent(stage, "used ", used * 4, " KiB / ", total * 4, " KiB ", used * 100 / total, "%\n");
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
    KernelConsole::writeFAccent(count, " frames allocated, ", freed, " freed: ", pass ? "PASS" : "FAIL", "\n");
}

void mapTest() {
    u64 frame = PhysicalMemory::allocFrame();
    if (!Paging::map(Paging::getKernelRootVirtual(), TEST_VIRT, frame, Paging::READ_WRITE | Paging::NO_EXECUTE)) {
        respond("map failed\n");
        return;
    }
    *reinterpret_cast<volatile u64*>(TEST_VIRT) = 0xC0FFEE;
    u64 back = *Memory::toVirtual<volatile u64>(frame);
    KernelConsole::writeFAccent("frame ", Hex{frame, 16}, " translate ",
        Hex{Paging::translate(Paging::getKernelRootVirtual(), TEST_VIRT), 16}, " read back ", Hex{back}, "\n");
    PhysicalMemory::freeFrame(Paging::unmap(Paging::getKernelRootVirtual(), TEST_VIRT));
}

void heapTest() {
    auto report = [](const char* stage) {
        Heap::Stats s = Heap::getHeapInfo();
        KernelConsole::writeFAccent(stage, "used ", s.usedBytes >> 10, " KiB | free ", s.freeBytes >> 10,
            " KiB | blocks ", s.blockCount, " | size ", s.heapSize >> 10, " KiB\n");
    };
    auto fail = [](const char* what, u64 i) { Panic::panic("heaptest: ", what, " (", i, ")"); };

    constexpr u64 N = 8;
    constexpr u64 sizes[N] = {1, 15, 16, 17, 100, 4096, 10000, 70000};
    constexpr u64 order[N] = {3, 0, 6, 1, 7, 4, 2, 5};
    u8* p[N];

    Heap::Stats start = Heap::getHeapInfo();
    report("start    ");
    for (u64 i = 0; i < N; ++i) {
        p[i] = static_cast<u8*>(Heap::alloc(sizes[i]));
        if (!p[i]) fail("alloc returned null", i);
        if (reinterpret_cast<u64>(p[i]) & 0xF) fail("unaligned pointer", i);
        memset(p[i], static_cast<int>(i + 1), sizes[i]);
    }
    report("alloc    ");

    for (u64 k = 0; k < N; ++k) {
        u64 i = order[k];
        for (u64 j = 0; j < sizes[i]; ++j)
            if (p[i][j] != i + 1) fail("pattern overwritten in block", i);
        Heap::free(p[i]);
    }
    report("freed    ");

    constexpr u64 M = 4096;
    constexpr u64 HEADER = 16; // sizeof(Block) in heap.cpp
    u8* a = static_cast<u8*>(Heap::alloc(M));
    u8* b = static_cast<u8*>(Heap::alloc(M));
    void* c = Heap::alloc(16);
    if (!a || !b || !c) fail("merge setup alloc returned null", 0);
    if (b != a + M + HEADER) fail("merge setup: A and B not adjacent", reinterpret_cast<u64>(b));
    Heap::free(a);
    Heap::free(b);

    u64 sizeBefore = Heap::getHeapInfo().heapSize;
    void* merged = Heap::alloc(M + HEADER + M);
    if (merged != a) fail("A and B not merged in place", reinterpret_cast<u64>(merged));
    if (Heap::getHeapInfo().heapSize != sizeBefore) fail("heap grew: merging broken", Heap::getHeapInfo().heapSize);
    report("merged   ");
    Heap::free(merged);
    Heap::free(c);

    u64* arr = new u64[512];
    for (u64 i = 0; i < 512; ++i) arr[i] = i * 3;
    for (u64 i = 0; i < 512; ++i)
        if (arr[i] != i * 3) fail("new[] data wrong", i);
    delete[] arr;
    struct Pair { u64 a, b; };
    Pair* pair = new Pair{1, 2};
    if (pair->a != 1 || pair->b != 2) fail("new data wrong", 0);
    delete pair;
    report("new/del  ");

    u64 usedNow = Heap::getHeapInfo().usedBytes;
    if (usedNow != start.usedBytes) fail("leak: used bytes not back to start", usedNow);

    respond("heaptest: PASS\n");
}

void stackTest() {
    u64 base = TEST_VIRT + STACK_SLOT - STACK_SIZE;
    u64* pt4 = Paging::getKernelRootVirtual();
    auto fail = [](const char* what) { Panic::panic("stacktest: ", what); };
    constexpr u64 STACK_FRAMES = STACK_SIZE / PAGE_SIZE;
    u64 before = PhysicalMemory::getUsedFrames();
    u64 during;
    {
        Stack s{pt4, base, STACK_SIZE, Paging::READ_WRITE | Paging::NO_EXECUTE};
        if (!s.valid()) fail("construction failed");
        if (!Paging::translate(pt4, base)) fail("base not mapped");
        if (!Paging::translate(pt4, s.top() - 8)) fail("top not mapped");
        if (Paging::translate(pt4, base - 8)) fail("mapping incorrect (guard area mapped)");
        *reinterpret_cast<volatile u64*>(s.top() - 8) = 0xC0FFEE;
        u64 phys = Paging::translate(pt4, s.top() - 8);
        if (*Memory::toVirtual<volatile u64>(phys) != 0xC0FFEE) fail("mapping incorrect (C0FFEE not found)");

        during = PhysicalMemory::getUsedFrames();
        if (during - before < STACK_FRAMES) fail("Incorrect frame allocation");
    }

    u64 after = PhysicalMemory::getUsedFrames();
    if (Paging::translate(pt4, base)) fail("unmapping fail");
    if (during - after != STACK_FRAMES) fail("freeing frames fail");
    if (after - before > 3) fail("frames leaked beyond page tables");

    respond("stacktest: PASS\n");
}

void addressSpaceTest() {
    constexpr u64 USER_VIRT = 0x400000;
    auto fail = [](const char* what) { Panic::panic("astest: ", what); };
    u64* kernelPt4 = Paging::getKernelRootVirtual();
    u64 before = PhysicalMemory::getUsedFrames();
    {
        AddressSpace as;
        if (!as.valid()) fail("construction failed");
        u64* pt4 = Memory::toVirtual<u64>(as.getRootPhysical());

        if (memcmp(pt4 + 256, kernelPt4 + 256, PAGE_SIZE / 2) != 0) fail("kernel half not copied");
        for (u64 i = 0; i < 256; ++i)
            if (pt4[i]) fail("user half not empty");

        u64 frame = PhysicalMemory::allocFrame();
        if (!frame) fail("out of frames");
        if (!Paging::map(pt4, USER_VIRT, frame, Paging::READ_WRITE | Paging::NO_EXECUTE)) fail("map failed");
        if (Paging::translate(pt4, USER_VIRT) != frame) fail("not mapped in address space");
        if (Paging::translate(kernelPt4, USER_VIRT)) fail("user mapping leaked into kernel pt4");
        if (PhysicalMemory::getUsedFrames() - before != 5) fail("expected pt4 + pt3 + pt2 + pt1 + page");

        *Memory::toVirtual<volatile u64>(frame) = 0xC0FFEE;

        u64 old = Paging::getCurrentRootPhysical();
        Paging::setCurrentRootPhysical(as.getRootPhysical());
        if (Paging::getCurrentRootPhysical() != as.getRootPhysical()) fail("cr3 not switched");
        u64 seen = *reinterpret_cast<volatile u64*>(USER_VIRT);
        *reinterpret_cast<volatile u64*>(USER_VIRT) = 0xBEEF;
        respond("astest: running on the new address space\n");
        Paging::setCurrentRootPhysical(old);

        if (seen != 0xC0FFEE) fail("wrong value through the user mapping");
        if (*Memory::toVirtual<volatile u64>(frame) != 0xBEEF) fail("write through the user mapping lost");
    }
    if (PhysicalMemory::getUsedFrames() != before) fail("frames leaked on destroy");

    respond("astest: PASS\n");
}

u64 shellRsp;         
u64 switchCounter;    
Task* switchTask;     

void switchTestFn() {
    for (;;) {
        ++switchCounter;
        switchTo(&switchTask->rsp, shellRsp);
    }
}

void switchTest() {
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

    KernelConsole::writeFAccent("switchtest: ", switchCounter, " round trips, PASS\n");
}

void spawnTestFn() {
    respond("Hello from task\n");
}

void spawnTest() {
    Scheduler::spawn(spawnTestFn);
    Scheduler::yield();
    respond("Back in shell\n");
    respond("spawntest: PASS\n");
}

void animate(u64 y, u32 hex) {
    constexpr u64 FRAMES = 400, SIZE = 16, STEP = 6, TICKS_PER_FRAME = 10; // ~4 s at 1000 Hz
    FrameBuffer& fb = FrameBuffer::get();
    colour bg = fb.makeColourH(0x121824); // console background
    colour fg = fb.makeColourH(hex);

    u64 oldX = 0;
    for (u64 f = 0; f < FRAMES; ++f) {
        u64 x = (f * STEP) % (fb.width - SIZE);
        fb.drawRect(oldX, y, oldX + SIZE, y + SIZE, bg); // erase last frame's square
        fb.drawRect(x, y, x + SIZE, y + SIZE, fg);
        oldX = x;

        Scheduler::sleep(TICKS_PER_FRAME);
    }
    fb.drawRect(oldX, y, oldX + SIZE, y + SIZE, bg);
}

void taskTestA() { animate(FrameBuffer::get().height - 60, 0xEF4444); } // red
void taskTestB() { animate(FrameBuffer::get().height - 30, 0x3B82F6); } // blue

void taskTest() {
    if (!Scheduler::spawn(taskTestA) || !Scheduler::spawn(taskTestB)) {
        respond("tasktest: spawn failed\n");
        return;
    }
    respond("tasktest: two tasks animating at the bottom; shell should stay usable\n");
}

u64 reapRuns; 
void reapTaskFn() { ++reapRuns; } 

void reapTest() {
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

    KernelConsole::writeFAccent("reaptest: ", N, " tasks ran and were freed, PASS\n");
}

constexpr u64 USER_CODE_VIRT = 0x400000;
constexpr u64 USER_DATA_VIRT = 0x800000;

struct UserProgram {
    Task* task;
    u64 dataFrame;
};

UserProgram spawnUserProgram(const u8* code, u64 len) {
    auto fail = [](const char* what) { Panic::panic("user program: ", what); };

    AddressSpace* space = new AddressSpace;
    if (!space->valid()) fail("address space construction failed");
    u64* pt4 = space->getRootVirtual();

    u64 codeFrame = PhysicalMemory::allocFrame();
    u64 dataFrame = PhysicalMemory::allocFrame();
    if (!codeFrame || !dataFrame) fail("out of frames");

    memset(Memory::toVirtual<u8>(codeFrame), 0, PAGE_SIZE);
    memcpy(Memory::toVirtual<u8>(codeFrame), code, len);
    memset(Memory::toVirtual<u8>(dataFrame), 0, PAGE_SIZE);

    if (!Paging::map(pt4, USER_CODE_VIRT, codeFrame, Paging::USER_SUPERVISOR)) fail("code map failed");
    if (!Paging::map(pt4, USER_DATA_VIRT, dataFrame,
            Paging::USER_SUPERVISOR | Paging::READ_WRITE | Paging::NO_EXECUTE)) fail("data map failed");

    Task* t = Scheduler::spawnUser(space, USER_CODE_VIRT, USER_DATA_VIRT + PAGE_SIZE);
    if (!t) fail("spawnUser failed");
    return {t, dataFrame};
}

void userTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("usertest: ", what, " (", Hex{v}, ")"); };

    static constexpr u8 code[] = {
        0x48, 0xC7, 0xC3, 0x00, 0x00, 0x80, 0x00,
        0x48, 0x8C, 0xC8,
        0x48, 0x89, 0x03,
        0x48, 0x89, 0x63, 0x10,
        0x48, 0xFF, 0x43, 0x08,
        0xEB, 0xFA,
    };

    for (u64 i = 0; i < 4; ++i) Scheduler::yield();
    u64 framesBefore = PhysicalMemory::getUsedFrames();
    u64 heapBefore = Heap::getHeapInfo().usedBytes;

    UserProgram p = spawnUserProgram(code, sizeof(code));
    volatile u64* data = Memory::toVirtual<volatile u64>(p.dataFrame);

    Scheduler::sleep(50);
    if (Paging::getCurrentRootPhysical() != Paging::getKernelRootPhysical())
        fail("shell resumed on a user cr3", Paging::getCurrentRootPhysical());
    if ((data[0] & 0xFFFF) != Selector::USER_CODE) fail("user code saw cs", data[0]);
    if (data[2] != USER_DATA_VIRT + PAGE_SIZE) fail("user code started with rsp", data[2]);

    u64 count = data[1];
    if (!count) fail("user loop never ran", count);
    Scheduler::sleep(50);
    if (data[1] <= count) fail("user loop not resumed after preemption", data[1]);

    KernelConsole::writeFAccent("usertest: ring 3 with cs ", Hex{data[0] & 0xFFFF},
        ", ", data[1], " loop iterations\n");

    {
        InterruptGuard g;
        p.task->state = Task::State::Finished;
    }
    for (u64 i = 0; i < 4; ++i) Scheduler::yield();

    u64 heapAfter = Heap::getHeapInfo().usedBytes;
    if (heapAfter != heapBefore) fail("heap not freed: usedBytes now", heapAfter);
    u64 framesAfter = PhysicalMemory::getUsedFrames();
    if (framesAfter > framesBefore + 3) fail("frames not freed: extra frames", framesAfter - framesBefore);

    respond("usertest: PASS\n");
}

void test() {
    memTest();
    mapTest();
    heapTest();
    stackTest();
    addressSpaceTest();
    switchTest();
    spawnTest();
    reapTest(); // before taskTest: its animating tasks would finish mid-measurement
    userTest();
    taskTest();
}

// --- Fault Tests (should panic / fault) ---

void pageFault() { (void)*reinterpret_cast<volatile u64*>(0xdead0000); }

void memPanic() {
    u64 frame = PhysicalMemory::allocFrame();
    PhysicalMemory::freeFrame(frame);
    PhysicalMemory::freeFrame(frame);
}

void unmapTest() {
    u64 frame = PhysicalMemory::allocFrame();
    (void)Paging::map(Paging::getKernelRootVirtual(), TEST_VIRT, frame, Paging::READ_WRITE | Paging::NO_EXECUTE);
    *reinterpret_cast<volatile u64*>(TEST_VIRT) = 1; // tlb caches
    PhysicalMemory::freeFrame(Paging::unmap(Paging::getKernelRootVirtual(), TEST_VIRT));
    (void)*reinterpret_cast<volatile u64*>(TEST_VIRT);
    respond("no fault: unmap/invlpg broken\n");
}

void roTest() {
    static const u64 ro = 1;
    *const_cast<volatile u64*>(&ro) = 2;
    respond("no fault: WP or .rodata flags broken\n");
}

void nxTest() {
    static u8 code[] = {0xC3}; // ret, in .data (NX)
    reinterpret_cast<void (*)()>(code)();
    respond("no fault: NX broken (ret ran)\n");
}

void userHltTest() {
    static constexpr u8 code[] = {0xF4};
    respond("expect #GP, error 0, cs 0x23\n");
    (void)spawnUserProgram(code, sizeof(code));
    Scheduler::sleep(100);
    respond("no fault: hlt ran in ring 3\n");
}

void userKernelReadTest() {
    static constexpr u8 code[] = {0x48, 0xA1, 0x00, 0x00, 0x00, 0x80, 0xFF, 0xFF, 0xFF, 0xFF};
    respond("expect #PF, error 0x5, cs 0x23\n");
    (void)spawnUserProgram(code, sizeof(code));
    Scheduler::sleep(100);
    respond("no fault: ring 3 read kernel memory\n");
}

// --- Command Interface ---

void runCommand(const char *cmd, const char *args, size_t argsLen) {
    if (match("help")) respond(HELP_MESSAGE); 
    else if(match("testhelp")) respond(TEST_HELP_MESSAGE);
    else if (matchAllowArgs("echo")) respond(args);
    else if (match("clear")) KernelConsole::clear();
    else if (match("mem")) displayMem();
    else if (match("heap")) displayHeap();
    else if (match("sched")) displayScheduler();
    else if (match("uptime")) displayUptime();
    else if (matchAllowArgs("sleep")) sleep(args);
    else if (match("reboot")) reboot();

    else if (match("int3")) asm volatile("int3");
    else if (match("keys")) logKeys();
    else if (match("memtest")) memTest();
    else if (match("maptest")) mapTest();
    else if (match("heaptest")) heapTest();
    else if (match("stacktest")) stackTest();
    else if (match("astest")) addressSpaceTest();
    else if (match("switchtest")) switchTest();
    else if (match("spawntest")) spawnTest();
    else if (match("tasktest")) taskTest();
    else if (match("reaptest")) reapTest();
    else if (match("usertest")) userTest();
    else if (match("test")) test();

    else if (match("pagefault")) pageFault();
    else if (match("mempanic")) memPanic();
    else if (match("unmaptest")) unmapTest();
    else if (match("rotest")) roTest();
    else if (match("nxtest")) nxTest();
    else if (match("userhlt")) userHltTest();
    else if (match("userkread")) userKernelReadTest();
    else respond(UNKNOWN_COMMAND_MESSAGE);
}

#undef match 
#undef matchAllowArgs
#undef respond

} // namespace


void KernelCommand::run() {
    for (;;) {
        char line[128];
        KernelConsole::getInput(line);

        char* cmd = String::skipChar(line);
        char* args = String::skipChar(String::split(cmd));
        size_t argsLen = String::len(args);

        runCommand(cmd, args, argsLen);
    }

}