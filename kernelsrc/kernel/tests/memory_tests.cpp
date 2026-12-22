#include "kernel/panic.hpp"
#include "kernel/tests/common.hpp"
#include "bytes.h" // IWYU pragma: export

#include "memory/address_space.hpp"
#include "memory/heap.hpp"
#include "memory/hhdm.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "memory/stack.hpp"

void Tests::memTest() {
    auto report = [](const char* stage) {
        u64 used{PhysicalMemory::getUsedFrames()}, total{PhysicalMemory::getTotalFrames()};
        info(stage, "used ", used * 4, " KiB / ", total * 4, " KiB ", used * 100 / total, "%\n");
    };

    u64 before{PhysicalMemory::getUsedFrames()};
    u64 target{PhysicalMemory::getTotalFrames() - before};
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
        if (p[1] != frame) Panic::panic("memtest: frame ", Hex{frame, 16}, " holds ", Hex{p[1], 16});
        u64 next = p[0];
        PhysicalMemory::freeFrame(frame);
        frame = next;
        if (++freed == count / 2) report("half freed  ");
    }
    report("end         ");

    if (count != target) Panic::panic("memtest: allocated ", count, " frames, expected ", target);
    if (freed != count) Panic::panic("memtest: freed ", freed, " of ", count, " frames");
    if (PhysicalMemory::getUsedFrames() != before)
        Panic::panic("memtest: used frames ", PhysicalMemory::getUsedFrames(), ", was ", before);
    info(count, " frames allocated, ", freed, " freed: PASS\n");
}

void Tests::mapTest() {
    u64* pt4 = Paging::getKernelRootVirtual();
    u64 frame = PhysicalMemory::allocFrame();
    if (!Paging::map(pt4, TEST_VIRT, frame, Paging::ReadWrite | Paging::NoExecute)) Panic::panic("maptest: map failed");

    *reinterpret_cast<volatile u64*>(TEST_VIRT) = 0xC0FFEE;
    u64 back = *Memory::toVirtual<volatile u64>(frame);
    u64 translated = Paging::translate(pt4, TEST_VIRT);
    if (translated != frame) Panic::panic("maptest: translate gave ", Hex{translated, 16}, ", frame is ", Hex{frame, 16});
    if (back != 0xC0FFEE) Panic::panic("maptest: read back ", Hex{back});
    info("frame ", Hex{frame, 16}, " translate ", Hex{translated, 16}, " read back ", Hex{back}, ", PASS\n");

    PhysicalMemory::freeFrame(Paging::unmap(pt4, TEST_VIRT));

    u64 dirty = PhysicalMemory::allocFrame();
    if (!dirty) Panic::panic("maptest: out of frames");
    memset(Memory::toVirtual<u8>(dirty), 0xAB, PAGE_SIZE);
    PhysicalMemory::freeFrame(dirty);

    u64 fresh = Paging::mapNew(pt4, TEST_VIRT, Paging::ReadWrite | Paging::NoExecute);
    if (!fresh) Panic::panic("maptest: mapNew failed");
    if (Paging::translate(pt4, TEST_VIRT) != fresh) Panic::panic("maptest: mapNew mapped ", Hex{Paging::translate(pt4, TEST_VIRT), 16}, ", returned ", Hex{fresh, 16});
    for (u64 i{0}; i < PAGE_SIZE / 8; ++i)
        if (reinterpret_cast<volatile u64*>(TEST_VIRT)[i]) Panic::panic("maptest: mapNew page not zeroed at ", i * 8, fresh == dirty ? " (reused dirty frame)" : "");
    info("mapNew frame ", Hex{fresh, 16}, fresh == dirty ? " (reused dirty frame)" : "", " zeroed, PASS\n");

    PhysicalMemory::freeFrame(Paging::unmap(pt4, TEST_VIRT));
}

void Tests::heapTest() {
    auto report = [](const char* stage) {
        Heap::Stats s = Heap::getHeapInfo();
        info(stage, "used ", s.usedBytes >> 10, " KiB | free ", s.freeBytes >> 10,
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

    info("heaptest: PASS\n");
}

void Tests::stackTest() {
    u64 base = TEST_VIRT + STACK_SLOT - STACK_SIZE;
    u64* pt4 = Paging::getKernelRootVirtual();
    auto fail = [](const char* what) { Panic::panic("stacktest: ", what); };
    constexpr u64 STACK_FRAMES = STACK_SIZE / PAGE_SIZE;
    u64 before = PhysicalMemory::getUsedFrames();
    u64 during;
    {
        Stack s{pt4, base, STACK_SIZE, Paging::ReadWrite | Paging::NoExecute};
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

    info("stacktest: PASS\n");
}

void Tests::addressSpaceTest() {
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
        if (!Paging::map(pt4, USER_CODE_VIRT, frame, Paging::ReadWrite | Paging::NoExecute)) fail("map failed");
        if (Paging::translate(pt4, USER_CODE_VIRT) != frame) fail("not mapped in address space");
        if (Paging::translate(kernelPt4, USER_CODE_VIRT)) fail("user mapping leaked into kernel pt4");
        if (PhysicalMemory::getUsedFrames() - before != 5) fail("expected pt4 + pt3 + pt2 + pt1 + page");

        *Memory::toVirtual<volatile u64>(frame) = 0xC0FFEE;

        u64 old = Paging::getCurrentRootPhysical();
        Paging::setCurrentRootPhysical(as.getRootPhysical());
        if (Paging::getCurrentRootPhysical() != as.getRootPhysical()) fail("cr3 not switched");
        u64 seen = *reinterpret_cast<volatile u64*>(USER_CODE_VIRT);
        *reinterpret_cast<volatile u64*>(USER_CODE_VIRT) = 0xBEEF;
        info("astest: running on the new address space\n");
        Paging::setCurrentRootPhysical(old);

        if (seen != 0xC0FFEE) fail("wrong value through the user mapping");
        if (*Memory::toVirtual<volatile u64>(frame) != 0xBEEF) fail("write through the user mapping lost");
    }
    if (PhysicalMemory::getUsedFrames() != before) fail("frames leaked on destroy");

    info("astest: PASS\n");
}

void Tests::pageFault() { (void)*reinterpret_cast<volatile u64*>(0xdead0000); }

void Tests::memPanic() {
    u64 frame = PhysicalMemory::allocFrame();
    PhysicalMemory::freeFrame(frame);
    PhysicalMemory::freeFrame(frame);
}

void Tests::unmapTest() {
    u64* pt4 = Paging::getKernelRootVirtual();
    u64 frame = PhysicalMemory::allocFrame();
    (void)Paging::map(pt4, TEST_VIRT, frame, Paging::ReadWrite | Paging::NoExecute);
    *reinterpret_cast<volatile u64*>(TEST_VIRT) = 1; // loads the TLB entry, so unmap must invlpg it
    PhysicalMemory::freeFrame(Paging::unmap(pt4, TEST_VIRT));
    (void)*reinterpret_cast<volatile u64*>(TEST_VIRT);
    respond("no fault: unmap/invlpg broken\n");
}

void Tests::roTest() {
    static const u64 ro = 1;
    *const_cast<volatile u64*>(&ro) = 2;
    respond("no fault: WP or .rodata flags broken\n");
}

void Tests::nxTest() {
    static u8 code[] = {0xC3}; // ret, in .data (NX)
    reinterpret_cast<void (*)()>(code)();
    respond("no fault: NX broken (ret ran)\n");
}
