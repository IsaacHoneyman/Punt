#include "kernel/console/shell.hpp"
#include "boot/limine/limine.h"
#include "boot/module.hpp"
#include "cpu/x86.hpp"
#include "drivers/pic.hpp"
#include "kernel/console/kernel_console.hpp"
#include "kernel/tests/tests.hpp"
#include "lib/string.hpp"
#include "memory/address_space.hpp"
#include "memory/heap.hpp"
#include "memory/memory_layout.hpp"
#include "memory/physical.hpp"
#include "scheduler/scheduler.hpp"
#include "user/elf.hpp"

namespace {

constexpr char HELP_MESSAGE[] = 
    "help          display this command menu\n"
    "testhelp      display list of test commands\n"
    "echo <arg>    print <arg> to the console\n"
    "clear         clear the screen and reset the cursor\n"
    "mem           physical memory information\n"
    "heap          heap information\n"
    "sched         scheduler information\n"
    "uptime        current uptime\n"
    "sleep <ms>    sleep for given milliseconds\n"
    "reboot        restart the CPU, (kills a VM)\n"
    "run <program> loads and executes a user program\n"
    "ls            list the programs that can be run\n";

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

void listPrograms() {
    usize shown{0};
    for (usize i{0}; i < Module::count(); ++i) {
        const limine_file* m = Module::get(i);
        if (!m || !Elf::valid(static_cast<const u8*>(m->address), m->size)) continue;
        KernelConsole::writeFAccent(String::afterLast(m->path), "  ", m->size, " bytes\n");
        ++shown;
    }
    if (!shown) respond("No programs\n");
}

void run(const char* args, usize argsLen) {
    if (argsLen == 0) { respond("Usage: run <program>\n"); return; }
    const limine_file* file = Module::find(args);
    if (!file) { KernelConsole::writeFAccent("No program called '", args, "'\n"); return; }
    AddressSpace* space = new AddressSpace;
    if (!space->valid()) { delete space; respond("No memory for address space\n"); return; }
    u64 entry = Elf::load(static_cast<const u8*>(file->address), file->size, *space);
    if (!entry) { delete space; respond("Process load failed\n"); return; }
    Task* t = Scheduler::spawnUser(space, entry, USER_STACK_TOP);
    if (!t) respond("Spawn failed\n");
    else KernelConsole::writeFAccent("Spawned task ", t->id, "\n");
}

// --- Command Interface ---

void runCommand(const char *cmd, const char *args, usize argsLen) {
    if (match("help")) respond(HELP_MESSAGE); 
    else if (matchAllowArgs("testhelp")) Tests::help(args, argsLen);
    else if (matchAllowArgs("echo")) respond(args);
    else if (match("clear")) KernelConsole::clear();
    else if (match("mem")) displayMem();
    else if (match("heap")) displayHeap();
    else if (match("sched")) displayScheduler();
    else if (match("uptime")) displayUptime();
    else if (matchAllowArgs("sleep")) sleep(args);
    else if (match("reboot")) reboot();
    else if (matchAllowArgs("run")) run(args, argsLen);
    else if (match("ls")) listPrograms();
    else if (!Tests::run(cmd, argsLen)) respond(UNKNOWN_COMMAND_MESSAGE);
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
        usize argsLen = String::len(args);

        runCommand(cmd, args, argsLen);
    }

}