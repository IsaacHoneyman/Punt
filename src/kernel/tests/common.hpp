#pragma once
#include "kernel/console/kernel_console.hpp"

namespace Tests {

extern bool quiet;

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
void taskTest();
void settle(); // waits out tasktest and reaps finished tasks, so none get freed mid-measurement

void userTest();
void systemCallTest();
void systemCallMiscTest();
void systemCallWriteTest();
void userFaultTest();

} // namespace Tests
