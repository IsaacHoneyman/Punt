#include "kernel/console/shell.hpp"
#include "cpu/x86.hpp"
#include "drivers/pic.hpp"
#include "filesystem/initrd.hpp"
#include "kernel/console/kernel_console.hpp"
#include "kernel/tests/tests.hpp"
#include "lib/string.hpp"
#include "memory/heap.hpp"
#include "memory/physical.hpp"
#include "scheduler/scheduler.hpp"
#include "scheduler/task.hpp"
#include "system_call_codes.h"
#include "user/elf.hpp"
#include "user/user.hpp"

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
    "ls            list the files in the initrd\n"
    "ps            list all processes and associated information\n";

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
        "tasks ", s.taskCount, " | running ", s.runningCount, " | ready ", s.readyCount, 
        " | sleeping ", s.sleepingCount, " | blocked ", s.blockedCount, " | finished ", s.finishedCount, 
        " | zombie ", s.zombieCount, "\n");
}

void displayUptime() {
    u64 ms = PIntervalTimer::getTick();
    KernelConsole::writeFAccent(ms / 60'000, "m ", (ms / 1000) % 60, "s\n");
}

void sleep(const char *args) {
    u64 ms;
    if (!String::parse(args, ms)) { respond("usage: sleep <ms>\n"); }
    else { 
        KernelConsole::writeFAccent("sleeping for ", ms, "ms\n");
        Scheduler::sleep(ms);        
    }
}

void reboot() {
    while (inByte(0x64) & 0x02) {}   
    outByte(0x64, 0xFE);
    halt();
}

void listFiles() {
    if (Initrd::count() == 0) { respond("no files\n"); return; }
    for (usize i{0}; i < Initrd::count(); ++i) {
        const Initrd::File* f = Initrd::get(i);
        KernelConsole::writeFAccent(f->name, "  ", f->size, " bytes", Elf::valid(f->data, f->size) ? "  program\n" : "\n");
    }
}

const char* stateName(Task::State state) {
    switch (state) {
        case Task::State::Ready:    return "ready   ";
        case Task::State::Running:  return "running ";
        case Task::State::Sleeping: return "sleeping";
        case Task::State::Blocked:  return "blocked ";
        case Task::State::Finished: return "finished";
        case Task::State::Zombie:   return "zombie  ";
    }
    return "unknown ";
}

void processStatus() {
    InterruptGuard g;

    KernelConsole::writeFAccent("  ID  PARENT  STATE       CPU MS   MEM KIB  HEAP KIB  MAIL  NAME\n");

    Task* t = Scheduler::getCurrent();
    do {
        KernelConsole::writeFAccent(Pad{t->id, 4}, Pad{t->parentId, 8}, "  ", stateName(t->state), Pad{t->cpuTicks, 10},
            Pad{t->space ? t->space->usedMemory() >> 10 : 0, 10}, Pad{t->space ? t->space->mappedHeap() >> 10 : 0, 10}, Pad{t->mailbox.count(), 6}, "  ", t->name, "\n");
        t = t->next;
    }
    while (t != Scheduler::getCurrent());
}

void run(const char* args, usize argsLen) {
    if (argsLen == 0) { respond("usage: run <program>\n"); return; }
    i64 result = User::spawn(args, 0);
    if (result == PuntNoProgram) { KernelConsole::writeFAccent("no program called '", args, "'\n"); return; }
    if (result == PuntBadProgram) { respond("process load failed\n"); return; }
    if (result < 0) { respond("no memory to spawn process\n"); return; }
    u64 pid = static_cast<u64>(result);
    KernelConsole::writeFAccent("spawned process ", pid, "\n");
    i64 code;
    if (Scheduler::wait(pid, Scheduler::getCurrent()->id, code) != PuntNoError) { respond("lost track of process\n"); return; }
    KernelConsole::writeFAccent("process ", pid, " exited with code ", code, "\n");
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
    else if ((match("reboot")) || (match("exit"))) reboot();
    else if (matchAllowArgs("run")) run(args, argsLen);
    else if (match("ls")) listFiles();
    else if (match("ps")) processStatus();
    else if (!Tests::run(cmd, argsLen)) respond(UNKNOWN_COMMAND_MESSAGE);
}

#undef match 
#undef matchAllowArgs
#undef respond

} // namespace


void KernelCommand::run() {
    ::run("phoebe.elf", String::len("phoebe.elf"));

    for (;;) {
        char line[128];
        KernelConsole::getInput(line);

        char* cmd = String::skipChar(line);
        char* args = String::skipChar(String::split(cmd));
        usize argsLen = String::len(args);

        runCommand(cmd, args, argsLen);
    }

}