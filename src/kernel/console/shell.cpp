#include "kernel/console/shell.hpp"
#include "cpu/x86.hpp"
#include "kernel/console/kernel_console.hpp"
#include "drivers/keyboard.hpp"
#include "drivers/pic.hpp"
#include "kernel/panic.hpp"
#include "lib/mem.hpp"
#include "lib/string.hpp"
#include "memory/heap.hpp"
#include "memory/hhdm.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"

namespace {

constexpr char HELP_MESSAGE[] = 
    "help       display this command menu\n"
    "testhelp   display list of test commands\n"
    "echo <arg> print <arg> to the console\n"
    "clear      clear the screen and reset the cursor\n"
    "mem        physical memory information\n"
    "heap       heap information\n"
    "uptime     current uptime\n"
    "sleep <ms> sleep for given milliseconds\n"
    "reboot     restart the CPU, (kills a VM)\n";

constexpr char TEST_HELP_MESSAGE[] = 
    "int3       run a breakpoint\n"
    "keys       logs key presses until escape is pressed\n"
    "memtest    runs memory test\n"
    "maptest    page table mapping test, should read 0xC0FFE\n"
    "heaptest   run heap test\n\n"
    
    "pagefault  intentional pagefault\n"
    "mempanic   performs a double free (should panic)\n"
    "unmaptest  check unmapping truly unmaps, should fault\n"
    "rotest     test data is read only, should fault\n"
    "nxtest     check non executable data can't be executed, should fault\n";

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
        "used ", s.usedBytes >> 10, " KiB | free ", s.freeBytes >> 10, " KiB | blocks ", s.blockCount, " | size ", s.heapSize >> 10, " KiB");
}

void displayUptime() {
    u64 ms = PIntervalTimer::getTick();
    KernelConsole::writeFAccent(ms / 60'000, "m ", (ms / 1000) % 60, "s\n");
}

void sleep(const char *args) {
    u64 ms;
    if (!String::parse(args, ms)) { respond("Usage: sleep <ms>\n"); }
    else { 
        u64 time = PIntervalTimer::getTick();
        KernelConsole::writeFAccent("Sleeping for ", ms, "ms\n");
        while (true) {
            asm volatile("hlt");
            if (PIntervalTimer::getTick() - time > ms) break;
        }                
    }
}

void reboot() {
    while (inByte(0x64) & 0x02) {}   
    outByte(0x64, 0xFE);
    halt();
}

// -- Test Commands ---

// Unused higher-half address for tests: not kernel image, not HHDM.
constexpr u64 TEST_VIRT = 0xffffc00000000000;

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
        if (!done) asm volatile("hlt");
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
    if (!Paging::map(Paging::getKernelPt4(), TEST_VIRT, frame, Paging::READ_WRITE | Paging::NO_EXECUTE)) {
        respond("map failed\n");
        return;
    }
    *reinterpret_cast<volatile u64*>(TEST_VIRT) = 0xC0FFEE;
    u64 back = *Memory::toVirtual<volatile u64>(frame);
    KernelConsole::writeFAccent("frame ", Hex{frame, 16}, " translate ",
        Hex{Paging::translate(Paging::getKernelPt4(), TEST_VIRT), 16}, " read back ", Hex{back}, "\n");
    PhysicalMemory::freeFrame(Paging::unmap(Paging::getKernelPt4(), TEST_VIRT));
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

    Heap::Stats before = Heap::getHeapInfo();
    void* big = Heap::alloc(before.heapSize - 16);
    if (!big) fail("whole-heap alloc returned null", 0);
    Heap::Stats merged = Heap::getHeapInfo();
    if (merged.heapSize != before.heapSize) fail("heap grew: merging broken", merged.heapSize);
    if (merged.blockCount != 1) fail("not merged into one block", merged.blockCount);
    report("merged   ");
    Heap::free(big);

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

    respond("heaptest: PASS\n");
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
    (void)Paging::map(Paging::getKernelPt4(), TEST_VIRT, frame, Paging::READ_WRITE | Paging::NO_EXECUTE);
    *reinterpret_cast<volatile u64*>(TEST_VIRT) = 1; // tlb caches
    PhysicalMemory::freeFrame(Paging::unmap(Paging::getKernelPt4(), TEST_VIRT));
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

// --- Command Interface ---

void runCommand(const char *cmd, const char *args, size_t argsLen) {
    if (match("help")) respond(HELP_MESSAGE); 
    else if(match("testhelp")) respond(TEST_HELP_MESSAGE);
    else if (matchAllowArgs("echo")) respond(args);
    else if (match("clear")) KernelConsole::clear();
    else if (match("mem")) displayMem();
    else if (match("heap")) displayHeap();
    else if (match("uptime")) displayUptime();
    else if (matchAllowArgs("sleep")) sleep(args);
    else if (match("reboot")) reboot();

    else if (match("int3")) asm volatile("int3");
    else if (match("keys")) logKeys();
    else if (match("memtest")) memTest();
    else if (match("maptest")) mapTest();
    else if (match("heaptest")) heapTest();

    else if (match("pagefault")) pageFault();
    else if (match("mempanic")) memPanic();
    else if (match("unmaptest")) unmapTest();
    else if (match("rotest")) roTest();
    else if (match("nxtest")) nxTest();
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