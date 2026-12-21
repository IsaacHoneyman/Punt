#include "kernel/tests/tests.hpp"
#include "drivers/keyboard.hpp"
#include "drivers/mouse.hpp"
#include "kernel/console/kernel_console.hpp"
#include "kernel/tests/common.hpp"
#include "lib/string.hpp"
#include "scheduler/scheduler.hpp"

namespace {

using namespace Tests;

void breakpoint() { asm volatile("int3"); }

void logKeys() {
    respond("Logging keys, press Esc to stop\n");
    Keyboard::Event e;
    for (bool done = false; !done;) {
        while (Keyboard::poll(e)) {
            if (e.key == Keyboard::Key::Escape && e.pressed) { done = true; break; }
            KernelConsole::writeFAccent(Hex{static_cast<u8>(e.key), 2}, e.pressed ? " down " : " up   ",
                "'", e.symbol >= ' ' ? e.symbol : ' ', "'", // control chars (\n, \b, \t) shown as blank
                e.shift ? " shift" : "", e.ctrl ? " ctrl" : "", e.alt ? " alt" : "", "\n");
        }
        if (!done) Scheduler::sleep(1);
    }
}

void logMouse() {
    respond("Logging mouse, press Esc to stop\n");
    Mouse::Event e;
    Keyboard::Event ke;
    while (Mouse::poll(e)) continue; // clear buffer first
    for (bool done = false; !done;) {
        while (Mouse::poll(e)) {
            KernelConsole::writeFAccent("left ", bool{e.left}, " | right ", bool{e.right}, " | middle ", bool{e.middle}, 
            " | dx ", e.dx, " | dy ", e.dy, "\n");
        }

        while (Keyboard::poll(ke)) if (ke.key == Keyboard::Key::Escape && ke.pressed)
            { done = true; break; }
        Scheduler::sleep(1);
    }
}

enum class Kind { Pass, Fault, Tool };

struct Test {
    const char* name;
    Kind kind;
    void (*fn)();
    const char* description;
};

constexpr Test TESTS[] = {
    {"memtest", Kind::Pass, memTest, "allocates every frame then frees them all"},
    {"maptest", Kind::Pass, mapTest, "map at TEST_VIRT read back via the HHDM, then mapNew gives a zeroed page"},
    {"heaptest", Kind::Pass, heapTest, "mixed allocations, alignment, out of order frees, merging, new/delete"},
    {"stacktest", Kind::Pass, stackTest, "Stack maps its pages, guard below stays unmapped, frames come back"},
    {"astest", Kind::Pass, addressSpaceTest, "new address space: kernel half copied, user half empty, cr3 switch"},
    {"switchtest", Kind::Pass, switchTest, "5 round trips through switchTo into a real Task"},
    {"spawntest", Kind::Pass, spawnTest, "spawned kernel task runs and returns to the shell"},
    {"reaptest", Kind::Pass, reapTest, "finished tasks get freed (run with no other tasks alive)"},
    {"usertest", Kind::Pass, userTest, "user task runs in ring 3 and is preempted, then freed"},
    {"systest", Kind::Pass, systemCallTest, "unknown syscall + exit from ring 3, registers kept, task freed"},
    {"sysmisc", Kind::Pass, systemCallMiscTest, "sleep, yield and getId syscalls return correctly"},
    {"syswrite", Kind::Pass, systemCallWriteTest, "write syscall prints and rejects bad fd / pointers"},
    {"userfault", Kind::Pass, userFaultTest, "faults in ring 3 kill the task, not the kernel"},
    {"ssetest", Kind::Pass, sseTest, "2 ring-3 tasks keep xmm0/xmm15/x87/MXCSR across 200 switches each, CR0/CR4 bits"},
    {"sysrsp", Kind::Pass, systemCallStackTest, "2 ring-3 tasks with different rsp values yield 200 times each, rsp kept"},
    {"sysptr", Kind::Pass, systemCallPointerTest, "write/read/share_create with unmapped, read-only and page-straddling buffers"},
    {"initrdtest", Kind::Pass, initrdTest, "initrd files: names, bounds, headers before the data, find/get"},
    {"initrdbad", Kind::Pass, initrdRejectTest, "corrupted copies of the initrd are rejected, edge cases accepted"},
    {"elftest", Kind::Pass, elfLoadTest, "loads libctest.elf: segment flags and bytes, stack, guard pages, frames back"},
    {"elfbad", Kind::Pass, elfRejectTest, "corrupted copies of libctest.elf (header, segments, entry) are all rejected"},
    {"growheap", Kind::Pass, growHeapTest, "heap starts after the program, grows by zeroed user pages, bad sizes rejected"},
    {"shmtest", Kind::Pass, sharedMemoryTest, "region shared by two spaces, refcounts, teardown in both orders, full table, bad ids"},
    {"libctest", Kind::Pass, libcTest, "libctest.elf checks printf, string.h, malloc/free/realloc/calloc, shared memory from ring 3"},
    {"ipctest", Kind::Pass, ipcTest, "ipctest.elf (and copies of itself as servers): mailboxes, timeouts, bad pointers, spawn, wait, ChildExited, grants, orphans"},
    {"cursortest", Kind::Pass, cursorTest, "cursor draws, restores what was under it, clamps at the corners, survives console output"},
    {"pagefault", Kind::Fault, pageFault, "intentional page fault (panics)"},
    {"mempanic", Kind::Fault, memPanic, "performs a double free (panics)"},
    {"unmaptest", Kind::Fault, unmapTest, "check unmapping truly unmaps (should fault)"},
    {"rotest", Kind::Fault, roTest, "test data is read only (should fault)"},
    {"nxtest", Kind::Fault, nxTest, "check non executable data can't be executed (should fault)"},
    {"int3", Kind::Tool, breakpoint, "run a breakpoint (dumps registers to serial, carries on)"},
    {"keys", Kind::Tool, logKeys, "logs key presses until escape is pressed"},
    {"mouse", Kind::Tool, logMouse, "logs mouse until escape is pressed"},
};

constexpr usize PASS_COUNT = []{
    usize n = 0;
    for (const Test& t : TESTS)
        if (t.kind == Kind::Pass) ++n;
    return n;
}();

void runAll() {
    KernelConsole::writeFAccent("running ", PASS_COUNT, " tests\n");
    u64 passed = 0;
    quiet = true;
    for (const Test& t : TESTS) {
        if (t.kind != Kind::Pass) continue;
        settle();
        t.fn();
        ++passed;
    }
    quiet = false;
    KernelConsole::writeFAccent("test: all ", passed, " tests PASS\n");
}

void listKind(const char* heading, Kind kind) {
    constexpr usize WIDTH = 64;
    respond(heading);
    usize column = String::len(heading);
    for (const Test& t : TESTS) {
        if (t.kind != kind) continue;
        usize len = String::len(t.name);
        if (column + 1 + len > WIDTH) {
            respond("\n ");
            column = 1;
        }
        KernelConsole::writeFAccent(" ", t.name);
        column += 1 + len;
    }
    respond("\n");
}

} // namespace

bool Tests::run(const char* name, usize argsLen) {
    if (argsLen) return false;
    if (String::equals(name, "test")) {
        runAll();
        return true;
    }
    for (const Test& t : TESTS) {
        if (String::equals(name, t.name)) {
            if (t.kind == Kind::Pass) settle();
            t.fn();
            return true;
        }
    }
    return false;
}

void Tests::help(const char* args, usize argsLen) {
    if (!argsLen) {
        listKind("tests (PASS or panic; test runs them all, one summary line):", Kind::Pass);
        listKind("fault on purpose:", Kind::Fault);
        listKind("tools:", Kind::Tool);
        respond("testhelp <name> describes one\n");
        return;
    }
    for (const Test& t : TESTS) {
        if (String::equals(args, t.name)) {
            KernelConsole::writeFAccent(t.name, ": ", t.description, "\n");
            return;
        }
    }
    KernelConsole::writeFAccent("No test named ", args, "\n");
}
