#pragma once
#include "kernel/console/kernel_console.hpp"

namespace Tests {

inline constexpr u64 USER_CODE_VIRT = 0x400000;
inline constexpr u64 USER_DATA_VIRT = 0x800000;

inline bool quiet = false;

template <typename... T>
void info(const T&... args) {
    if (!quiet) KernelConsole::writeFAccent(args...);
}

inline void respond(const char* s) { KernelConsole::write(s, true); }

void memTest();
void mapTest();
void heapTest();
void stackTest();
void addressSpaceTest();
void pageFault();
void memPanic();
void unmapTest();
void roTest();
void nxTest();

void switchTest();
void spawnTest();
void reapTest();
void settle(); // reaps finished tasks, so none get freed mid-measurement

void userTest();
void systemCallTest();
void systemCallMiscTest();
void systemCallWriteTest();
void userFaultTest();
void sseTest();
void systemCallStackTest();
void systemCallPointerTest();
void initrdTest();
void initrdRejectTest();
void elfLoadTest();
void elfRejectTest();
void growHeapTest();
void sharedMemoryTest();
void libcTest();
void ipcTest();

void cursorTest();

} // namespace Tests
