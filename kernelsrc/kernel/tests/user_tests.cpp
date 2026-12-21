#include "cpu/gdt.hpp"
#include "cpu/x86.hpp"
#include "filesystem/initrd.hpp"
#include "kernel/panic.hpp"
#include "kernel/tests/common.hpp"
#include "lib/bytes.hpp"
#include "memory/address_space.hpp"
#include "memory/heap.hpp"
#include "memory/hhdm.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "memory/shared.hpp"
#include "scheduler/scheduler.hpp"
#include "scheduler/task.hpp"
#include "user/elf.hpp"
#include "user/user.hpp"
#include "system_call_codes.h"

namespace {

struct UserProgram {
    Task* task;
    u64 dataFrame;
};

// code page at USER_CODE_VIRT (user, read-only, executable), data/stack page at USER_DATA_VIRT (user, RW, NX)
UserProgram spawnUserProgram(const u8* code, u64 len) {
    auto fail = [](const char* what) { Panic::panic("user program: ", what); };

    AddressSpace* space = new AddressSpace;
    if (!space->valid()) fail("address space construction failed");
    u64* pt4 = space->getRootVirtual();

    u64 codeFrame = Paging::mapNew(pt4, Tests::USER_CODE_VIRT, Paging::UserSupervisor);
    if (!codeFrame) fail("code map failed");
    u64 dataFrame = Paging::mapNew(pt4, Tests::USER_DATA_VIRT, Paging::UserSupervisor | Paging::ReadWrite | Paging::NoExecute);
    if (!dataFrame) fail("data map failed");
    memcpy(Memory::toVirtual<u8>(codeFrame), code, len);

    Task* t = Scheduler::spawnUser(space, Tests::USER_CODE_VIRT, Tests::USER_DATA_VIRT + PAGE_SIZE);
    if (!t) fail("spawnUser failed");
    return {t, dataFrame};
}

struct Snapshot {
    u64 frames, heap, tasks;
};

Snapshot takeSnapshot() {
    for (u64 i = 0; i < 4; ++i) Scheduler::yield();
    return {PhysicalMemory::getUsedFrames(), Heap::getHeapInfo().usedBytes, Scheduler::getSchedulerInfo().taskCount};
}

void checkReaped(const char* test, const Snapshot& before) {
    auto fail = [test](const char* what, u64 v) { Panic::panic(test, ": ", what, " (", v, ")"); };
    for (u64 i = 0; i < 4; ++i) Scheduler::yield();
    Snapshot after{PhysicalMemory::getUsedFrames(), Heap::getHeapInfo().usedBytes, Scheduler::getSchedulerInfo().taskCount};
    if (after.tasks != before.tasks) fail("task not reaped: tasks now", after.tasks);
    if (after.heap != before.heap) fail("heap not freed: usedBytes now", after.heap);
    if (after.frames > before.frames + 3) fail("frames not freed: extra frames", after.frames - before.frames);
}

void checkKernelCr3(const char* test) {
    if (Paging::getCurrentRootPhysical() != Paging::getKernelRootPhysical())
        Panic::panic(test, ": shell resumed on a user cr3 (", Hex{Paging::getCurrentRootPhysical()}, ")");
}

} // namespace

void Tests::userTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("usertest: ", what, " (", Hex{v}, ")"); };

    static constexpr u8 code[] = {
        0x48, 0xC7, 0xC3, 0x00, 0x00, 0x80, 0x00,
        0x48, 0x8C, 0xC8,
        0x48, 0x89, 0x03,
        0x48, 0x89, 0x63, 0x10,
        0x48, 0xFF, 0x43, 0x08,
        0xEB, 0xFA,
    };

    Snapshot before = takeSnapshot();
    UserProgram p = spawnUserProgram(code, sizeof(code));
    volatile u64* data = Memory::toVirtual<volatile u64>(p.dataFrame);

    Scheduler::sleep(50);
    checkKernelCr3("usertest");
    if ((data[0] & 0xFFFF) != Selector::USER_CODE) fail("user code saw cs", data[0]);
    if (data[2] != USER_DATA_VIRT + PAGE_SIZE) fail("user code started with rsp", data[2]);

    u64 count = data[1];
    if (!count) fail("user loop never ran", count);
    Scheduler::sleep(50);
    if (data[1] <= count) fail("user loop not resumed after preemption", data[1]);

    info("usertest: ring 3 with cs ", Hex{data[0] & 0xFFFF}, ", ", data[1], " loop iterations\n");

    {
        InterruptGuard g;
        p.task->state = Task::State::Finished;
    }
    checkReaped("usertest", before);

    info("usertest: PASS\n");
}

void Tests::systemCallTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("systest: ", what, " (", Hex{v}, ")"); };

    static constexpr u8 code[] = {
        0x48, 0xC7, 0xC3, 0x00, 0x00, 0x80, 0x00,
        0x49, 0xC7, 0xC4, 0x34, 0x12, 0x00, 0x00,
        0x48, 0xC7, 0xC5, 0x78, 0x56, 0x00, 0x00,
        0xB8, 0x63, 0x00, 0x00, 0x00,
        0x0F, 0x05,
        0x48, 0x89, 0x03,
        0x4C, 0x89, 0x63, 0x08,
        0x48, 0x89, 0x6B, 0x10,
        0x48, 0x89, 0x63, 0x18,
        0x48, 0xC7, 0x43, 0x20, 0x01, 0x00, 0x00, 0x00,
        0xBF, 0x2A, 0x00, 0x00, 0x00,
        0x31, 0xC0,
        0x0F, 0x05,
        0x48, 0xC7, 0x43, 0x28, 0x01, 0x00, 0x00, 0x00,
        0xEB, 0xFE,
    };

    Snapshot before = takeSnapshot();
    UserProgram p = spawnUserProgram(code, sizeof(code));
    volatile u64* data = Memory::toVirtual<volatile u64>(p.dataFrame);

    Scheduler::sleep(50);
    checkKernelCr3("systest");
    if (data[4] != 1) fail("never returned from the unknown syscall", data[4]);
    if (static_cast<i64>(data[0]) != PuntNoSystemCall) fail("unknown syscall did not return NoSystemCall", data[0]);
    if (data[1] != 0x1234) fail("r12 not preserved", data[1]);
    if (data[2] != 0x5678) fail("rbp not preserved", data[2]);
    if (data[3] != USER_DATA_VIRT + PAGE_SIZE) fail("rsp changed across syscall", data[3]);
    if (data[5] != 0) fail("exit returned to user code", data[5]);
    info("systest: unknown syscall returned NoSystemCall, exit(42) stopped the task\n");

    checkReaped("systest", before);
    info("systest: PASS\n");
}

void Tests::systemCallMiscTest() {
    auto fail = [](const char* what, i64 v) { Panic::panic("sysmisc: ", what, " (", v, ")"); };

    static constexpr u8 code[] = {
        0x48, 0xC7, 0xC3, 0x00, 0x00, 0x80, 0x00, 0xBF, 0x05, 0x00, 0x00, 0x00,
        0xB8, 0x01, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x03, 0xB8, 0x02,
        0x00, 0x00, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x43, 0x08, 0xB8, 0x03, 0x00,
        0x00, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x43, 0x10, 0x48, 0xC7, 0x43, 0x18,
        0x01, 0x00, 0x00, 0x00, 0x31, 0xFF, 0x31, 0xC0, 0x0F, 0x05, 0xEB, 0xFE,
    };

    Snapshot before = takeSnapshot();
    UserProgram p = spawnUserProgram(code, sizeof(code));
    u64 id = p.task->id;
    volatile i64* data = Memory::toVirtual<volatile i64>(p.dataFrame);

    Scheduler::sleep(50);
    if (data[3] != 1) fail("program did not reach exit", data[3]);
    if (data[0] != PuntNoError) fail("sleep returned", data[0]);
    if (data[1] != PuntNoError) fail("yield returned", data[1]);
    if (data[2] != static_cast<i64>(id)) fail("getId returned", data[2]);
    checkReaped("sysmisc", before);

    info("sysmisc: sleep, yield and getId returned correctly, PASS\n");
}

void Tests::systemCallWriteTest() {
    auto fail = [](const char* what, i64 v) { Panic::panic("syswrite: ", what, " (", v, ")"); };

    static constexpr u8 code[] = {
        0x48, 0xC7, 0xC3, 0x00, 0x00, 0x80, 0x00, 0xBF, 0x01, 0x00, 0x00, 0x00,
        0x48, 0x8D, 0x35, 0x94, 0x00, 0x00, 0x00, 0xBA, 0x03, 0x00, 0x00, 0x00,
        0xB8, 0x10, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x03, 0xBF, 0x01,
        0x00, 0x00, 0x00, 0x48, 0xC7, 0xC6, 0x00, 0x00, 0x00, 0x80, 0xBA, 0x08,
        0x00, 0x00, 0x00, 0xB8, 0x10, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x48, 0x89,
        0x43, 0x08, 0xBF, 0x01, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x35, 0x5D, 0x00,
        0x00, 0x00, 0x48, 0xC7, 0xC2, 0xFF, 0xFF, 0xFF, 0xFF, 0xB8, 0x10, 0x00,
        0x00, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x43, 0x10, 0xBF, 0x02, 0x00, 0x00,
        0x00, 0x48, 0x8D, 0x35, 0x3F, 0x00, 0x00, 0x00, 0xBA, 0x03, 0x00, 0x00,
        0x00, 0xB8, 0x10, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x43, 0x18,
        0xBF, 0x01, 0x00, 0x00, 0x00, 0x48, 0xBE, 0xF0, 0xFF, 0xFF, 0xFF, 0xFF,
        0x7F, 0x00, 0x00, 0xBA, 0x20, 0x00, 0x00, 0x00, 0xB8, 0x10, 0x00, 0x00,
        0x00, 0x0F, 0x05, 0x48, 0x89, 0x43, 0x20, 0x48, 0xC7, 0x43, 0x28, 0x01,
        0x00, 0x00, 0x00, 0x31, 0xFF, 0x31, 0xC0, 0x0F, 0x05, 0xEB, 0xFE, 0x68,
        0x69, 0x0A,
    };

    respond(quiet ? "syswrite: \"hi\" below is its output\n" : "syswrite: expect \"hi\" once on the next line\n");
    Snapshot before = takeSnapshot();
    UserProgram p = spawnUserProgram(code, sizeof(code));
    volatile i64* data = Memory::toVirtual<volatile i64>(p.dataFrame);

    Scheduler::sleep(50);
    if (data[5] != 1) fail("program did not reach exit", data[5]);
    if (data[0] != 3) fail("write(1, \"hi\\n\", 3) returned", data[0]);
    if (data[1] != PuntBadAddress) fail("kernel address returned", data[1]);
    if (data[2] != PuntBadAddress) fail("wrapping len returned", data[2]);
    if (data[3] != PuntBadFileDescriptor) fail("fd 2 returned", data[3]);
    if (data[4] != PuntBadAddress) fail("range past USER_END returned", data[4]);
    checkReaped("syswrite", before);

    info("syswrite: result 3, bad address / wrap / fd / past USER_END rejected, PASS\n");
}

void Tests::userFaultTest() {
    static constexpr u8 hlt[] = {0xF4};
    static constexpr u8 kernelRead[] = {0x48, 0xA1, 0x00, 0x00, 0x00, 0x80, 0xFF, 0xFF, 0xFF, 0xFF};

    Snapshot before = takeSnapshot();
    (void)spawnUserProgram(hlt, sizeof(hlt));
    (void)spawnUserProgram(kernelRead, sizeof(kernelRead));
    Scheduler::sleep(50);
    checkReaped("userfault", before);

    info("userfault: #GP and #PF from ring 3 killed their tasks, shell alive, PASS\n");
}

void Tests::sseTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("ssetest: ", what, " (", Hex{v}, ")"); };

    u64 cr0, cr4;
    asm volatile("mov %0, cr0" : "=r"(cr0));
    asm volatile("mov %0, cr4" : "=r"(cr4));
    if (cr0 & (u64{1} << 2)) fail("CR0.EM set", cr0);
    if (!(cr0 & (u64{1} << 1))) fail("CR0.MP clear", cr0);
    if (cr0 & (u64{1} << 3)) fail("CR0.TS set", cr0);
    if (!(cr4 & (u64{1} << 9))) fail("CR4.OSFXSR clear", cr4);
    if (!(cr4 & (u64{1} << 10))) fail("CR4.OSXMMEXCPT clear", cr4);

    // records its starting xmm0/MXCSR/FCW, loads the seed into xmm0, xmm15 and the x87 stack and the
    // MXCSR value into MXCSR, then 200 times: spin, yield syscall, check all four; [0] = 1 ok / 2 bad
    static constexpr u8 code[] = {
        0xBB, 0x00, 0x00, 0x80, 0x00, 0x0F, 0xAE, 0x5B, 0x20, 0xD9, 0x7B, 0x28,
        0x66, 0x48, 0x0F, 0x7E, 0xC0, 0x48, 0x89, 0x43, 0x18, 0x49, 0xBD, 0x11,
        0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0xC7, 0x43, 0x30, 0x80, 0x1F,
        0x00, 0x00, 0x0F, 0xAE, 0x53, 0x30, 0x66, 0x49, 0x0F, 0x6E, 0xC5, 0x66,
        0x4D, 0x0F, 0x6E, 0xFD, 0x4C, 0x89, 0x6B, 0x40, 0xDF, 0x6B, 0x40, 0x41,
        0xBC, 0xC8, 0x00, 0x00, 0x00, 0xBA, 0x50, 0xC3, 0x00, 0x00, 0xFF, 0xCA,
        0x75, 0xFC, 0xB8, 0x02, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x66, 0x48, 0x0F,
        0x7E, 0xC0, 0x4C, 0x39, 0xE8, 0x75, 0x36, 0x66, 0x4C, 0x0F, 0x7E, 0xF8,
        0x4C, 0x39, 0xE8, 0x75, 0x2C, 0xD9, 0xC0, 0xDF, 0x7B, 0x48, 0x48, 0x8B,
        0x43, 0x48, 0x4C, 0x39, 0xE8, 0x75, 0x1E, 0x0F, 0xAE, 0x5B, 0x38, 0x8B,
        0x43, 0x38, 0x3B, 0x43, 0x30, 0x75, 0x12, 0x48, 0xFF, 0x43, 0x08, 0x41,
        0xFF, 0xCC, 0x75, 0xB9, 0x48, 0xC7, 0x03, 0x01, 0x00, 0x00, 0x00, 0xEB,
        0x0B, 0x48, 0x89, 0x43, 0x10, 0x48, 0xC7, 0x03, 0x02, 0x00, 0x00, 0x00,
        0xEB, 0xFE,
    };
    constexpr usize SEED_OFFSET = 0x17, MXCSR_OFFSET = 0x22;
    constexpr u64 SEEDS[2] = {0x1111111111111111, 0x2222222222222222};
    constexpr u32 MXCSRS[2] = {0x1F80, 0x3F80}; // the second rounds down, so a lost MXCSR shows
    constexpr u64 ITERATIONS = 200;

    Snapshot before = takeSnapshot();
    UserProgram programs[2];
    volatile u64* data[2];
    for (usize i{0}; i < 2; ++i) {
        u8 patched[sizeof(code)];
        memcpy(patched, code, sizeof(code));
        memcpy(patched + SEED_OFFSET, &SEEDS[i], sizeof(SEEDS[i]));
        memcpy(patched + MXCSR_OFFSET, &MXCSRS[i], sizeof(MXCSRS[i]));
        programs[i] = spawnUserProgram(patched, sizeof(patched));
        u64 state = reinterpret_cast<u64>(programs[i].task->fpuState);
        if (state % 16) fail("fpuState not 16-byte aligned", state);
        data[i] = Memory::toVirtual<volatile u64>(programs[i].dataFrame);
    }

    for (u64 waited{0}; (!data[0][0] || !data[1][0]) && waited < 5000; waited += 10) Scheduler::sleep(10);
    checkKernelCr3("ssetest");

    for (usize i{0}; i < 2; ++i) {
        if (data[i][0] == 0) fail("task never finished (killed? #UD means SSE is off, see serial)", i);
        if (data[i][0] == 2) fail("a register changed across a switch, it read", data[i][2]);
        if (data[i][1] != ITERATIONS) fail("wrong number of iterations", data[i][1]);
        if (data[i][3] != 0) fail("new task's xmm0 not zero", data[i][3]);
        if (data[i][4] != 0x1F80) fail("new task's MXCSR not the default", data[i][4]);
        if (data[i][5] != 0x037F) fail("new task's x87 control word not the default", data[i][5]);
    }
    info("ssetest: 2 tasks x ", ITERATIONS, " switches, xmm0/xmm15/x87/MXCSR kept, clean start\n");

    {
        InterruptGuard g;
        for (UserProgram& p : programs) p.task->state = Task::State::Finished;
    }
    checkReaped("ssetest", before);

    info("ssetest: PASS\n");
}

void Tests::systemCallStackTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("sysrsp: ", what, " (", Hex{v}, ")"); };

    // sets rsp to its own value, then 200 times: yield syscall, check rsp; [0] = 1 ok / 2 bad, [1] count, [2] bad rsp
    static constexpr u8 code[] = {
        0xBB, 0x00, 0x00, 0x80, 0x00, 0x49, 0xBD, 0x11, 0x11, 0x11, 0x11, 0x11,
        0x11, 0x11, 0x11, 0x4C, 0x89, 0xEC, 0x41, 0xBC, 0xC8, 0x00, 0x00, 0x00,
        0xB8, 0x02, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x4C, 0x39, 0xEC, 0x75, 0x12,
        0x48, 0xFF, 0x43, 0x08, 0x41, 0xFF, 0xCC, 0x75, 0xEB, 0x48, 0xC7, 0x03,
        0x01, 0x00, 0x00, 0x00, 0xEB, 0xFE, 0x48, 0x89, 0x63, 0x10, 0x48, 0xC7,
        0x03, 0x02, 0x00, 0x00, 0x00, 0xEB, 0xFE,
    };
    constexpr usize RSP_OFFSET = 0x07;
    constexpr u64 RSPS[2] = {USER_DATA_VIRT + 0xF00, USER_DATA_VIRT + 0xE80};
    constexpr u64 ITERATIONS = 200;

    Snapshot before = takeSnapshot();
    UserProgram programs[2];
    volatile u64* data[2];
    for (usize i{0}; i < 2; ++i) {
        u8 patched[sizeof(code)];
        memcpy(patched, code, sizeof(code));
        memcpy(patched + RSP_OFFSET, &RSPS[i], sizeof(RSPS[i]));
        programs[i] = spawnUserProgram(patched, sizeof(patched));
        data[i] = Memory::toVirtual<volatile u64>(programs[i].dataFrame);
    }

    for (u64 waited{0}; (!data[0][0] || !data[1][0]) && waited < 5000; waited += 10) Scheduler::sleep(10);
    checkKernelCr3("sysrsp");

    for (usize i{0}; i < 2; ++i) {
        if (data[i][0] == 0) fail("task never finished (killed? see serial)", i);
        if (data[i][0] == 2) fail("returned from a syscall with another task's rsp", data[i][2]);
        if (data[i][1] != ITERATIONS) fail("wrong number of iterations", data[i][1]);
    }
    info("sysrsp: 2 tasks x ", ITERATIONS, " yields, each kept its own rsp\n");

    {
        InterruptGuard g;
        for (UserProgram& p : programs) p.task->state = Task::State::Finished;
    }
    checkReaped("sysrsp", before);

    info("sysrsp: PASS\n");
}

void Tests::systemCallPointerTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("sysptr: ", what, " (", Hex{v}, ")"); };

    // runs each call below in order, storing its result in [1 + i], then [0] = 1 and spins
    static constexpr u8 code[] = {
        0xBB, 0x00, 0x00, 0x80, 0x00, 0xC7, 0x83, 0xFC, 0x0F, 0x00, 0x00, 0x6F,
        0x6B, 0x20, 0x20, 0xB8, 0x10, 0x00, 0x00, 0x00, 0xBF, 0x01, 0x00, 0x00,
        0x00, 0xBE, 0x00, 0x00, 0x90, 0x00, 0xBA, 0x04, 0x00, 0x00, 0x00, 0x0F,
        0x05, 0x48, 0x89, 0x43, 0x08, 0xB8, 0x10, 0x00, 0x00, 0x00, 0xBF, 0x01,
        0x00, 0x00, 0x00, 0xBE, 0xFE, 0x0F, 0x80, 0x00, 0xBA, 0x04, 0x00, 0x00,
        0x00, 0x0F, 0x05, 0x48, 0x89, 0x43, 0x10, 0xB8, 0x10, 0x00, 0x00, 0x00,
        0xBF, 0x01, 0x00, 0x00, 0x00, 0xBE, 0xFC, 0x0F, 0x80, 0x00, 0xBA, 0x04,
        0x00, 0x00, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x43, 0x18, 0xB8, 0x10, 0x00,
        0x00, 0x00, 0xBF, 0x01, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x35, 0x9A, 0x00,
        0x00, 0x00, 0xBA, 0x01, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x43,
        0x20, 0xB8, 0x11, 0x00, 0x00, 0x00, 0x31, 0xFF, 0xBE, 0x00, 0x00, 0x40,
        0x00, 0xBA, 0x04, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x43, 0x28,
        0xB8, 0x11, 0x00, 0x00, 0x00, 0x31, 0xFF, 0x48, 0xBE, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x7F, 0x00, 0x00, 0xBA, 0x04, 0x00, 0x00, 0x00, 0x0F, 0x05,
        0x48, 0x89, 0x43, 0x30, 0xB8, 0x21, 0x00, 0x00, 0x00, 0xBF, 0x00, 0x10,
        0x00, 0x00, 0xBE, 0x00, 0x00, 0x40, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x43,
        0x38, 0xB8, 0x21, 0x00, 0x00, 0x00, 0xBF, 0x00, 0x10, 0x00, 0x00, 0xBE,
        0x00, 0x00, 0x90, 0x00, 0x0F, 0x05, 0x48, 0x89, 0x43, 0x40, 0xB8, 0x21,
        0x00, 0x00, 0x00, 0x31, 0xFF, 0x48, 0x8D, 0xB3, 0x00, 0x01, 0x00, 0x00,
        0x0F, 0x05, 0x48, 0x89, 0x43, 0x48, 0xB8, 0x21, 0x00, 0x00, 0x00, 0xBF,
        0x00, 0x10, 0x00, 0x00, 0xBE, 0xFC, 0x0F, 0x80, 0x00, 0x0F, 0x05, 0x48,
        0x89, 0x43, 0x50, 0x48, 0xC7, 0x03, 0x01, 0x00, 0x00, 0x00, 0xEB, 0xFE,
        0x0A,
    };
    struct Case {
        const char* what;
        i64 expected;
    };
    static constexpr Case CASES[] = {
        {"write from an unmapped page", PuntBadAddress},
        {"write running from a mapped page into an unmapped one", PuntBadAddress},
        {"write ending exactly at the end of a page", 4},
        {"write from the read-only code page", 1},
        {"read into the read-only code page", PuntBadAddress},
        {"read into a range with no page tables at all", PuntBadAddress},
        {"share_create result into the read-only code page", PuntBadAddress},
        {"share_create result into an unmapped page", PuntBadAddress},
        {"share_create of size 0", PuntNoMemory},
        {"share_create result straddling into an unmapped page", PuntBadAddress},
    };

    Snapshot before = takeSnapshot();
    respond(quiet ? "sysptr: \"ok\" below is its output\n" : "sysptr: expect \"ok\" once on the next line\n");
    UserProgram p = spawnUserProgram(code, sizeof(code));
    volatile u64* data = Memory::toVirtual<volatile u64>(p.dataFrame);

    for (u64 waited{0}; !data[0] && waited < 5000; waited += 10) Scheduler::sleep(10);
    checkKernelCr3("sysptr");
    if (data[0] != 1) fail("task never finished (killed? see serial)", data[0]);

    for (usize i{0}; i < sizeof(CASES) / sizeof(CASES[0]); ++i) {
        if (static_cast<i64>(data[1 + i]) != CASES[i].expected)
            Panic::panic("sysptr: ", CASES[i].what, ": expected ", CASES[i].expected, ", got ", static_cast<i64>(data[1 + i]));
    }
    info("sysptr: ", sizeof(CASES) / sizeof(CASES[0]), " pointer cases rejected or accepted correctly\n");

    {
        InterruptGuard g;
        p.task->state = Task::State::Finished;
    }
    checkReaped("sysptr", before);

    info("sysptr: PASS\n");
}

namespace {

constexpr u32 SEGMENT_LOAD = 1;
constexpr u32 SEGMENT_INTERPRETER = 3;
constexpr u32 SEGMENT_EXECUTE = 1;
constexpr u32 SEGMENT_WRITE = 2;

u64 leafEntry(u64* pt4, u64 virt) {
    u64* table = pt4;
    for (usize i{0}; i < 3; ++i) {
        u64 e = table[(virt >> PT_SHIFTS[i]) & 511];
        if (!(e & Paging::Present)) return 0;
        table = Memory::toVirtual<u64>(e & ADDRESS_MASK);
    }
    return table[(virt >> PT_SHIFTS[3]) & 511];
}

// Programs from the initrd run as long as they like (they can sleep), so wait for the task count to drop
// back rather than sleeping a fixed time. False if it hasn't after timeoutMs.
bool waitForExit(u64 taskCount, u64 timeoutMs) {
    for (u64 waited{0}; waited < timeoutMs; waited += 10) {
        for (u64 i = 0; i < 4; ++i) Scheduler::yield(); // reaping happens inside yield
        if (Scheduler::getSchedulerInfo().taskCount <= taskCount) return true;
        Scheduler::sleep(10);
    }
    return false;
}

// libctest.elf is the fixture for the ELF tests: it is always in the initrd and has code, read-only
// and writable segments
const Initrd::File* testProgram(const char* test) {
    const Initrd::File* f = Initrd::find("libctest.elf");
    if (!f) Panic::panic(test, ": libctest.elf missing from the initrd");
    return f;
}

} // namespace

void Tests::elfLoadTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("elftest: ", what, " (", Hex{v}, ")"); };

    const Initrd::File* f = testProgram("elftest");
    const u8* data = f->data;
    auto h = reinterpret_cast<const Elf::Header*>(data);
    auto ph = reinterpret_cast<const Elf::ProgramHeader*>(data + h->progHeaderOffset);
    u64 segments{0}, pages{0};

    Snapshot before = takeSnapshot();
    {
        AddressSpace space;
        if (!space.valid()) fail("address space construction failed", 0);
        u64* pt4 = space.getRootVirtual();

        u64 entry = Elf::load(data, f->size, space);
        if (entry != h->entry) fail("load returned wrong entry", entry);

        for (u64 i{0}; i < h->progHeaderNum; ++i) {
            const Elf::ProgramHeader& p = ph[i];
            if (p.type != SEGMENT_LOAD) continue;
            ++segments;
            bool write = p.flags & SEGMENT_WRITE, execute = p.flags & SEGMENT_EXECUTE;

            for (u64 page{alignDown(p.addressVirt)}; page < alignUp(p.addressVirt + p.memSize); page += PAGE_SIZE, ++pages) {
                u64 e = leafEntry(pt4, page);
                if (!(e & Paging::Present)) fail("segment page not mapped", page);
                if (!(e & Paging::UserSupervisor)) fail("segment page not user", page);
                if (static_cast<bool>(e & Paging::ReadWrite) != write) fail("segment page write flag wrong", page);
                if (static_cast<bool>(e & Paging::NoExecute) == execute) fail("segment page execute flag wrong", page);
            }

            for (u64 j{0}; j < p.memSize; ++j) {
                u8 expected = j < p.fileSize ? data[p.offset + j] : 0;
                u8 actual = *Memory::toVirtual<u8>(Paging::translate(pt4, p.addressVirt + j));
                if (actual != expected) fail("segment byte differs from file at", p.addressVirt + j);
            }
        }
        if (!segments) fail("no load segments in libctest.elf", 0);

        for (u64 page{USER_STACK_BOTTOM}; page < USER_STACK_TOP; page += PAGE_SIZE) {
            u64 e = leafEntry(pt4, page);
            if (!(e & Paging::Present)) fail("stack page not mapped", page);
            if (!(e & Paging::UserSupervisor) || !(e & Paging::ReadWrite) || !(e & Paging::NoExecute))
                fail("stack page flags wrong", e);
        }
        if (leafEntry(pt4, USER_STACK_TOP) & Paging::Present) fail("page above the stack mapped", USER_STACK_TOP);
        if (leafEntry(pt4, USER_STACK_BOTTOM - PAGE_SIZE) & Paging::Present) fail("guard below the stack mapped", USER_STACK_BOTTOM - PAGE_SIZE);
        if (leafEntry(pt4, 0) & Paging::Present) fail("page 0 mapped", 0);
        if (Paging::translate(Paging::getKernelRootVirtual(), h->entry)) fail("program mapped into the kernel pt4", h->entry);
    }
    checkReaped("elftest", before);

    info("elftest: ", segments, " segments (", pages, " pages) + stack, flags, bytes and guards correct, PASS\n");
}

void Tests::elfRejectTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("elfbad: ", what, " (", v, ")"); };

    const Initrd::File* f = testProgram("elfbad");
    u64 size = f->size;
    u8* copy = static_cast<u8*>(Heap::alloc(size));
    if (!copy) fail("no heap for the copy", size);
    memcpy(copy, f->data, size);
    auto h = reinterpret_cast<Elf::Header*>(copy);
    auto ph = reinterpret_cast<Elf::ProgramHeader*>(copy + h->progHeaderOffset);

    u64 code{~u64{0}}, other{~u64{0}};
    for (u64 i{0}; i < h->progHeaderNum; ++i) {
        if (ph[i].type != SEGMENT_LOAD) continue;
        if (ph[i].flags & SEGMENT_EXECUTE) { if (code == ~u64{0}) code = i; }
        else if (other == ~u64{0}) other = i;
    }
    if (code == ~u64{0} || other == ~u64{0}) fail("libctest.elf needs a code and a non-executable segment", h->progHeaderNum);

    Snapshot before = takeSnapshot();
    {
        AddressSpace space;
        if (!Elf::load(copy, size, space)) fail("unmodified copy rejected", 0);
    }

    u64 rejected{0};
    auto expectReject = [&](const char* what, auto corrupt, u64 len) {
        memcpy(copy, f->data, size);
        corrupt();
        AddressSpace space;
        if (Elf::valid(copy, len)) fail(what, rejected);
        if (Elf::load(copy, len, space)) fail(what, rejected);
        ++rejected;
    };

    expectReject("truncated header accepted", []{}, sizeof(Elf::Header) - 1);
    expectReject("bad magic accepted", [&]{ copy[1] = 'X'; }, size);
    expectReject("32-bit class accepted", [&]{ copy[4] = 1; }, size);
    expectReject("big endian accepted", [&]{ copy[5] = 2; }, size);
    expectReject("bad identity version accepted", [&]{ copy[6] = 0; }, size);
    expectReject("linux os abi accepted", [&]{ copy[7] = 3; }, size);
    expectReject("relocatable accepted", [&]{ h->type = 1; }, size);
    expectReject("shared object accepted", [&]{ h->type = 3; }, size);
    expectReject("aarch64 machine accepted", [&]{ h->machine = 0xB7; }, size);
    expectReject("bad header version accepted", [&]{ h->version = 0; }, size);
    expectReject("wrong program header size accepted", [&]{ h->progHeaderSize = 32; }, size);
    expectReject("no program headers accepted", [&]{ h->progHeaderNum = 0; }, size);
    expectReject("misaligned program headers accepted", [&]{ h->progHeaderOffset += 1; }, size);
    expectReject("program headers past end accepted", [&]{ h->progHeaderOffset = ~u64{7}; }, size);
    expectReject("program header table overrun accepted", [&]{ h->progHeaderNum = 0xFFFF; }, size);
    expectReject("interpreter segment accepted", [&]{ ph[other].type = SEGMENT_INTERPRETER; }, size);
    expectReject("empty segment accepted", [&]{ ph[other].memSize = 0; ph[other].fileSize = 0; }, size);
    expectReject("file size over mem size accepted", [&]{ ph[other].fileSize = ph[other].memSize + 1; }, size);
    expectReject("segment data past end accepted", [&]{ ph[other].offset = size - 1; }, size);
    expectReject("wrapping segment offset accepted", [&]{ ph[other].offset = ~u64{0}; }, size);
    expectReject("segment in page 0 accepted", [&]{ ph[other].addressVirt = 0x10; }, size);
    expectReject("kernel half segment accepted", [&]{ ph[other].addressVirt = KERNEL_START; }, size);
    expectReject("wrapping segment address accepted", [&]{ ph[other].addressVirt = ~u64{0} - 0x10; }, size);
    expectReject("segment over the stack accepted", [&]{ ph[other].addressVirt = USER_STACK_BOTTOM - 8; }, size);
    expectReject("overlapping segments accepted", [&]{ ph[other].addressVirt = ph[code].addressVirt + 8; }, size);
    expectReject("entry in data accepted", [&]{ h->entry = ph[other].addressVirt; }, size);
    expectReject("entry in page 0 accepted", [&]{ h->entry = 0x10; }, size);
    expectReject("entry past code accepted", [&]{ h->entry = ph[code].addressVirt + ph[code].memSize; }, size);
    expectReject("file cut before segment data accepted", []{}, ph[code].offset + 1);

    checkReaped("elfbad", before);
    Heap::free(copy);

    info("elfbad: ", rejected, " corrupted files rejected, nothing leaked, PASS\n");
}

void Tests::growHeapTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("growheap: ", what, " (", Hex{v}, ")"); };
    constexpr u64 HEAP_FLAGS = Paging::Present | Paging::UserSupervisor | Paging::ReadWrite | Paging::NoExecute;
    constexpr u64 LIMIT = USER_STACK_BOTTOM - PAGE_SIZE;

    Snapshot before = takeSnapshot();
    {
        AddressSpace bare; // never loaded, so it has no heap
        if (!bare.valid()) fail("address space construction failed", 0);
        if (bare.growHeap(0) != PuntNoMemory) fail("heapless space answered growHeap(0)", 0);
        if (bare.growHeap(PAGE_SIZE) != PuntNoMemory) fail("heapless space grew", 0);
    }
    {
        const Initrd::File* f = testProgram("growheap");
        auto h = reinterpret_cast<const Elf::Header*>(f->data);
        auto ph = reinterpret_cast<const Elf::ProgramHeader*>(f->data + h->progHeaderOffset);
        u64 top{0};
        for (u64 i{0}; i < h->progHeaderNum; ++i)
            if (ph[i].type == SEGMENT_LOAD && ph[i].addressVirt + ph[i].memSize > top) top = ph[i].addressVirt + ph[i].memSize;

        AddressSpace space;
        if (!space.valid()) fail("address space construction failed", 0);
        if (!Elf::load(f->data, f->size, space)) fail("load failed", 0);
        u64* pt4 = space.getRootVirtual();
        const u64 start = alignUp(top);

        if (space.growHeap(0) != static_cast<i64>(start)) fail("heap doesn't start at the page after the last segment", space.growHeap(0));
        if (leafEntry(pt4, start) & Paging::Present) fail("empty heap already mapped", start);
        space.setHeapStart(start + 16 * PAGE_SIZE);
        if (space.growHeap(0) != static_cast<i64>(start)) fail("second setHeapStart moved the heap", space.growHeap(0));

        if (space.growHeap(100) != static_cast<i64>(start)) fail("growHeap(100) didn't return the old end", 0);
        if (space.growHeap(0) != static_cast<i64>(start + 100)) fail("end not moved by 100", space.growHeap(0));
        if ((leafEntry(pt4, start) & HEAP_FLAGS) != HEAP_FLAGS) fail("first heap page flags wrong", leafEntry(pt4, start));
        if (leafEntry(pt4, start + PAGE_SIZE) & Paging::Present) fail("mapped past the end's page", start + PAGE_SIZE);

        if (space.growHeap(3 * PAGE_SIZE) != static_cast<i64>(start + 100)) fail("unaligned old end not returned", 0);
        u64 end = start + 100 + 3 * PAGE_SIZE;
        for (u64 page{start}; page < alignUp(end); page += PAGE_SIZE) {
            u64 e = leafEntry(pt4, page);
            if ((e & HEAP_FLAGS) != HEAP_FLAGS) fail("heap page flags wrong", page);
            const u8* bytes = Memory::toVirtual<u8>(e & ADDRESS_MASK);
            for (u64 j{0}; j < PAGE_SIZE; ++j)
                if (bytes[j]) fail("heap page not zeroed", page + j);
        }
        if (leafEntry(pt4, alignUp(end)) & Paging::Present) fail("mapped past the end's page", alignUp(end));

        const u64 rejected[] = {~u64{0}, static_cast<u64>(-static_cast<i64>(PAGE_SIZE)), LIMIT - end + 1, u64{1} << 63};
        for (u64 bad : rejected) {
            if (space.growHeap(bad) != PuntNoMemory) fail("oversized or negative growth accepted", bad);
            if (space.growHeap(0) != static_cast<i64>(end)) fail("rejected growth moved the end", space.growHeap(0));
        }
        if (leafEntry(pt4, LIMIT) & Paging::Present) fail("guard page below the stack mapped", LIMIT);
        if (leafEntry(pt4, alignUp(end)) & Paging::Present) fail("rejected growth mapped pages", alignUp(end));
    }
    checkReaped("growheap", before);

    info("growheap: start after the program, old end returned, zeroed U/RW/NX pages, bad sizes rejected, PASS\n");
}

void Tests::sharedMemoryTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("shmtest: ", what, " (", Hex{v}, ")"); };
    constexpr u64 FLAGS = Paging::Present | Paging::UserSupervisor | Paging::ReadWrite | Paging::NoExecute;
    constexpr u64 PAGES = 3;

    Snapshot before = takeSnapshot();

    // one region shared by two address spaces, unmapped by hand
    {
        AddressSpace a, b;
        if (!a.valid() || !b.valid()) fail("address space construction failed", 0);
        u64* pa = a.getRootVirtual();
        u64* pb = b.getRootVirtual();

        u64 addrA{0};
        i64 id = Shared::create(PAGES * PAGE_SIZE - 100, a, addrA);
        if (id <= 0) fail("create failed", id);
        if (addrA != SHARED_START) fail("first region not at SHARED_START", addrA);
        Shared::MemoryObject* region = Shared::find(id);
        if (!region) fail("find can't see a new region", id);
        if (region->getPageCount() != PAGES) fail("size not rounded up to whole pages", region->getPageCount());
        for (u64 i{0}; i < PAGES; ++i) {
            u64 e = leafEntry(pa, addrA + i * PAGE_SIZE);
            if ((e & FLAGS) != FLAGS) fail("page flags not P/U/RW/NX", e);
            if ((e & ADDRESS_MASK) != region->getFrame(i)) fail("page not backed by the region's frame", i);
            const u8* bytes = Memory::toVirtual<u8>(region->getFrame(i));
            for (u64 j{0}; j < PAGE_SIZE; ++j)
                if (bytes[j]) fail("frame not zeroed", i * PAGE_SIZE + j);
        }
        if (leafEntry(pa, addrA + PAGES * PAGE_SIZE) & Paging::Present) fail("guard page after the region mapped", 0);

        u64 framesBefore = PhysicalMemory::getUsedFrames();
        u64 addr2{0};
        i64 id2 = Shared::create(PAGE_SIZE, a, addr2);
        if (id2 <= 0 || id2 == id) fail("second create failed or reused an id", id2);
        if (addr2 != SHARED_START + (PAGES + 1) * PAGE_SIZE) fail("second region doesn't leave one guard page", addr2);
        if (a.unmapShared(id2) != PuntNoError) fail("unmapping the second region failed", id2);
        if (Shared::find(id2)) fail("region still in the table after its only mapping went", id2);
        if (PhysicalMemory::getUsedFrames() != framesBefore) fail("second region's frame not freed", PhysicalMemory::getUsedFrames() - framesBefore);

        i64 addrB = Shared::map(id, b);
        if (addrB != static_cast<i64>(SHARED_START)) fail("map into a fresh space not at SHARED_START", addrB);
        for (u64 i{0}; i < PAGES; ++i)
            if ((leafEntry(pb, addrB + i * PAGE_SIZE) & ADDRESS_MASK) != region->getFrame(i)) fail("second space sees a different frame", i);

        u64 seenFirst, seenLast;
        {
            InterruptGuard g; // a preempt would come back on the kernel's cr3
            u64 old = Paging::getCurrentRootPhysical();
            Paging::setCurrentRootPhysical(a.getRootPhysical());
            reinterpret_cast<volatile u64*>(addrA)[0] = 0xC0FFEE;
            reinterpret_cast<volatile u64*>(addrA + PAGES * PAGE_SIZE)[-1] = 0xBEEF;
            Paging::setCurrentRootPhysical(b.getRootPhysical());
            seenFirst = reinterpret_cast<volatile u64*>(addrB)[0];
            seenLast = reinterpret_cast<volatile u64*>(addrB + PAGES * PAGE_SIZE)[-1];
            Paging::setCurrentRootPhysical(old);
        }
        if (seenFirst != 0xC0FFEE) fail("write in the first space not seen by the second", seenFirst);
        if (seenLast != 0xBEEF) fail("write to the last byte not seen by the second", seenLast);

        u64 dummy{0};
        if (Shared::map(id, a) != PuntAlreadyMapped) fail("mapping a region twice in one space accepted", id);
        if (Shared::map(0, b) != PuntBadHandle) fail("id 0 mapped", 0);
        if (Shared::map(id + 1000, b) != PuntBadHandle) fail("unknown id mapped", id + 1000);
        if (a.unmapShared(id + 1000) != PuntBadHandle) fail("unknown id unmapped", id + 1000);
        if (Shared::create(0, a, dummy) >= 0) fail("size 0 accepted", 0);
        if (Shared::create((u64{UINT16_MAX} + 1) * PAGE_SIZE, a, dummy) >= 0) fail("more pages than u16 accepted", 0);
        if (Shared::create(~u64{0}, a, dummy) >= 0) fail("size that wraps when rounded accepted", 0);

        if (a.unmapShared(id) != PuntNoError) fail("unmap from the first space failed", id);
        if (leafEntry(pa, addrA) & Paging::Present) fail("page still mapped after unmap", addrA);
        if (Shared::find(id) != region) fail("region freed while the second space still maps it", id);
        if (*Memory::toVirtual<volatile u64>(region->getFrame(0)) != 0xC0FFEE) fail("data lost after the first unmap", 0);
        if (a.unmapShared(id) != PuntBadHandle) fail("unmapping twice accepted", id);
        if (b.unmapShared(id) != PuntNoError) fail("unmap from the second space failed", id);
        if (Shared::find(id)) fail("region outlived its last mapping", id);
        if (Shared::map(id, a) != PuntBadHandle) fail("freed region mapped again", id);
    }

    // a space destroyed with a region still mapped, in both orders
    for (u64 order{0}; order < 2; ++order) {
        AddressSpace* a = new AddressSpace;
        AddressSpace* b = new AddressSpace;
        if (!a->valid() || !b->valid()) fail("address space construction failed", order);
        u64 addr{0};
        i64 id = Shared::create(2 * PAGE_SIZE, *a, addr);
        if (id <= 0) fail("create failed", id);
        if (Shared::map(id, *b) < 0) fail("map failed", id);
        Shared::MemoryObject* region = Shared::find(id);
        *Memory::toVirtual<volatile u64>(region->getFrame(1)) = 0xFEED;

        delete (order ? b : a);
        if (Shared::find(id) != region) fail("region freed while still mapped elsewhere, order", order);
        if (*Memory::toVirtual<volatile u64>(region->getFrame(1)) != 0xFEED) fail("data lost when a space died, order", order);
        delete (order ? a : b);
        if (Shared::find(id)) fail("region outlived both spaces, order", order);
    }

    // full table: create rejected, nothing left behind
    {
        AddressSpace a, b, c;
        if (!a.valid() || !b.valid() || !c.valid()) fail("address space construction failed", 0);
        u64 addr{0};
        i64 warm = Shared::create(PAGE_SIZE, c, addr); // builds c's page tables so the failed create can't add frames
        if (warm <= 0 || c.unmapShared(warm) != PuntNoError) fail("warm-up create/unmap failed", warm);

        i64 ids[SHARED_REGION_CAP];
        for (u64 i{0}; i < SHARED_REGION_CAP; ++i) {
            ids[i] = Shared::create(PAGE_SIZE, i < SHARED_REGION_CAP / 2 ? a : b, addr);
            if (ids[i] <= 0) fail("filling the table failed at", i);
        }

        u64 framesFull = PhysicalMemory::getUsedFrames();
        u64 heapFull = Heap::getHeapInfo().usedBytes;
        u64 next{SHARED_START + 2 * PAGE_SIZE};
        if (Shared::create(PAGE_SIZE, c, addr) != PuntTooMany) fail("create into a full table not rejected", 0);
        if (leafEntry(c.getRootVirtual(), next) & Paging::Present) fail("rejected region left mapped in its creator", next);
        if (PhysicalMemory::getUsedFrames() != framesFull) fail("rejected region's frame leaked", PhysicalMemory::getUsedFrames() - framesFull);
        if (Heap::getHeapInfo().usedBytes != heapFull) fail("rejected region's object leaked", Heap::getHeapInfo().usedBytes - heapFull);

        if (a.unmapShared(ids[0]) != PuntNoError) fail("unmap from a full table failed", ids[0]);
        i64 last = Shared::create(PAGE_SIZE, c, addr);
        if (last <= 0) fail("create after freeing a slot failed", last);
    } // all 64 regions go through the teardown path here

    checkReaped("shmtest", before);
    info("shmtest: shared between spaces, P/U/RW/NX zeroed pages, guard pages, refcounts, teardown both orders, full table, bad ids, PASS\n");
}

void Tests::libcTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("libctest: ", what, " (", v, ")"); };

    const Initrd::File* f = Initrd::find("libctest.elf");
    if (!f) fail("libctest.elf missing from the initrd", 0);
    auto h = reinterpret_cast<const Elf::Header*>(f->data);
    auto ph = reinterpret_cast<const Elf::ProgramHeader*>(f->data + h->progHeaderOffset);

    // The program keeps its result in a global that starts with this magic. Find it in the writable
    // segment's file bytes to learn its address, so the frame behind it can be read after the program exits.
    struct Report {
        char magic[8];
        u32 done, checks, failures, firstFailure;
    };
    constexpr char MAGIC[8] = {'P', 'U', 'N', 'T', 'L', 'I', 'B', 'C'};
    u64 reportVirt{0};
    for (u64 i{0}; i < h->progHeaderNum && !reportVirt; ++i) {
        const Elf::ProgramHeader& p = ph[i];
        if (p.type != SEGMENT_LOAD || !(p.flags & SEGMENT_WRITE)) continue;
        for (u64 j{0}; j + sizeof(Report) <= p.fileSize; j += 4)
            if (memcmp(f->data + p.offset + j, MAGIC, sizeof(MAGIC)) == 0) { reportVirt = p.addressVirt + j; break; }
    }
    if (!reportVirt) fail("report global not found in libctest.elf", 0);

    respond("libctest: libctest.elf's output is below\n");
    Snapshot before = takeSnapshot();
    AddressSpace* space = new AddressSpace;
    if (!space->valid()) fail("address space construction failed", 0);
    u64 entry = Elf::load(f->data, f->size, *space);
    if (!entry) fail("load failed", 0);
    u64 reportPhys = Paging::translate(space->getRootVirtual(), reportVirt);
    if (!reportPhys || (reportPhys & (PAGE_SIZE - 1)) + sizeof(Report) > PAGE_SIZE) fail("report not on one mapped page", reportVirt);
    volatile Report* report = Memory::toVirtual<volatile Report>(reportPhys);
    if (!Scheduler::spawnUser(space, entry, USER_STACK_TOP)) fail("spawnUser failed", 0);

    if (!waitForExit(before.tasks, 5000)) fail("libctest.elf still running after 5 s", 0);
    // the frame was freed with the address space, but nothing has reused it yet (as with the other tests' data pages)
    u32 done = report->done, checks = report->checks, failures = report->failures, firstFailure = report->firstFailure;
    checkKernelCr3("libctest");
    checkReaped("libctest", before);
    if (done != 1) fail("program didn't finish its checks, reached check", checks);
    if (failures) fail("checks failed, the first was check", firstFailure);

    info("libctest: ", checks, " libc checks from ring 3, PASS\n");
}

void Tests::ipcTest() {
    auto fail = [](const char* what, i64 v) { Panic::panic("ipctest: ", what, " (", v, ")"); };

    Snapshot before = takeSnapshot();
    u64 self = Scheduler::getCurrent()->id;
    i64 pid = User::spawn("ipctest.elf", self);
    if (pid < 0) fail("spawning ipctest.elf failed", pid);

    // find skips zombies, so this ends once the program has exited (wait alone has no timeout)
    for (u64 waited{0}; Scheduler::find(pid); waited += 10) {
        if (waited >= 10000) fail("ipctest.elf still running after 10 s", pid);
        Scheduler::sleep(10);
    }
    i64 code;
    if (Scheduler::wait(pid, self, code) != PuntNoError) fail("wait on ipctest.elf failed", pid);
    if (!waitForExit(before.tasks, 6000)) fail("server tasks still alive: tasks now", Scheduler::getSchedulerInfo().taskCount);
    checkKernelCr3("ipctest");
    checkReaped("ipctest", before);
    if (code <= 0) fail("checks failed, the first was check", -code);

    info("ipctest: ", code, " IPC, spawn and wait checks from ring 3, PASS\n");
}
