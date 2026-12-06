#include "cpu/gdt.hpp"
#include "cpu/x86.hpp"
#include "kernel/panic.hpp"
#include "kernel/tests/common.hpp"
#include "lib/bytes.hpp"
#include "memory/address_space.hpp"
#include "memory/heap.hpp"
#include "memory/hhdm.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "scheduler/scheduler.hpp"
#include "scheduler/task.hpp"
#include "user/system_call.hpp"

namespace {

constexpr u64 USER_CODE_VIRT = 0x400000;
constexpr u64 USER_DATA_VIRT = 0x800000;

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

    u64 codeFrame = PhysicalMemory::allocFrame();
    u64 dataFrame = PhysicalMemory::allocFrame();
    if (!codeFrame || !dataFrame) fail("out of frames");

    memset(Memory::toVirtual<u8>(codeFrame), 0, PAGE_SIZE);
    memcpy(Memory::toVirtual<u8>(codeFrame), code, len);
    memset(Memory::toVirtual<u8>(dataFrame), 0, PAGE_SIZE);

    if (!Paging::map(pt4, USER_CODE_VIRT, codeFrame, Paging::UserSupervisor)) fail("code map failed");
    if (!Paging::map(pt4, USER_DATA_VIRT, dataFrame,
            Paging::UserSupervisor | Paging::ReadWrite | Paging::NoExecute)) fail("data map failed");

    Task* t = Scheduler::spawnUser(space, USER_CODE_VIRT, USER_DATA_VIRT + PAGE_SIZE);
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
    if (static_cast<i64>(data[0]) != SystemCall::NoSystemCall) fail("unknown syscall did not return NoSystemCall", data[0]);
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
    if (data[0] != SystemCall::NoError) fail("sleep returned", data[0]);
    if (data[1] != SystemCall::NoError) fail("yield returned", data[1]);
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
    if (data[1] != SystemCall::BadAddress) fail("kernel address returned", data[1]);
    if (data[2] != SystemCall::BadAddress) fail("wrapping len returned", data[2]);
    if (data[3] != SystemCall::BadFileDescriptor) fail("fd 2 returned", data[3]);
    if (data[4] != SystemCall::BadAddress) fail("range past USER_END returned", data[4]);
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
