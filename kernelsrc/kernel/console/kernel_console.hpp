#pragma once 
#include "lib/format.hpp"

// Console in kernel space for debugging / error screens
namespace KernelConsole {
    void init(); 
    bool ready();

    void runPanic();

    void clear();
    void write(char c, bool accent=false);
    void write(const char* c, bool accent=false);
    void getInput(char (&out)[128]);
    u64 readLine(char* out, u64 max, bool newLine = true);
    
    template<Writeable... T>
    void writeF(const T&... args) { Format::to([](char c) { write(c); }, args...); }

    template<Writeable... T>
    void writeFAccent(const T&... args) { Format::to([](char c) { write(c, true); }, args...); }
}