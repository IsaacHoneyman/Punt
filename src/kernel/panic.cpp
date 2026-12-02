#include "kernel/panic.hpp"
#include "cpu/idt.hpp"
#include "cpu/x86.hpp"
#include "drivers/console/kernel_console.hpp"
#include "drivers/serial.hpp"

namespace {

bool panicking = false;

constexpr const char* exceptionNames[32] = {
    "Divide Error", "Debug", "Non-Maskable Interrupt", "Breakpoint",
    "Overflow", "BOUND Range Exceeded", "Invalid Opcode", "Device Not Available",
    "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS", "Segment Not Present",
    "Stack-Segment Fault", "General Protection Fault", "Page Fault", "Reserved",
    "x87 Floating-Point Error", "Alignment Check", "Machine Check", "SIMD Floating-Point Exception",
    "Virtualization Exception", "Control Protection Exception", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Hypervisor Injection Exception", "VMM Communication Exception", "Security Exception", "Reserved",
};

void put(const char* s, bool accent = false) {
    Serial::write(s);
    if (KernelConsole::ready()) KernelConsole::write(s, accent);
}

void putChar(char c) {
    Serial::write(c);
    if (KernelConsole::ready()) KernelConsole::write(c);
}

void serialPut(char c) { Serial::write(c); }

void begin(const char* what) {
    asm volatile("cli"); // no timer or keyboard interrupts while we draw

    if (panicking) { // the panic path itself crashed: serial only, then stop
        Serial::write("\n[panic during panic] ");
        Serial::write(what);
        Serial::write("\n");
        halt();
    }
    panicking = true;

    if (KernelConsole::ready()) KernelConsole::runPanic();
    put("KERNEL PANIC\n\n", true);
}

template <typename Put>
void dumpFrame(Put put, const InterruptFrame& f) {
    const char* name = f.vector < 32 ? exceptionNames[f.vector] : "Unknown";
    Format::to(put, name, " (vector ", f.vector, ", error ", Hex{f.errorCode, 16}, ")\n\n");

    Format::to(put, "rip    ", Hex{f.rip, 16}, "  cs  ", Hex{f.cs, 16}, "  rflags ", Hex{f.rflags, 16}, "\n");
    Format::to(put, "rsp    ", Hex{f.rsp, 16}, "  ss  ", Hex{f.ss, 16}, "\n");
    u64 cr3; asm volatile("mov %0, cr3" : "=r"(cr3));
    Format::to(put, "cr3    ", Hex{cr3, 16}, "\n");

    if (f.vector == 14) { // page fault: cr2 holds the address that faulted
        u64 cr2; asm volatile("mov %0, cr2" : "=r"(cr2));
        Format::to(put, "cr2    ", Hex{cr2, 16}, "\n\n");
        u64 ec = f.errorCode;
        Format::to(put, "fault  ",
            (ec & 1)  ? "protection"         : "not-present",   // bit 0 P
            (ec & 2)  ? " write"             : " read",         // bit 1 W/R
            (ec & 4)  ? " user"              : " kernel",       // bit 2 U/S
            (ec & 8)  ? " reserved-bit"      : "",              // bit 3 RSVD
            (ec & 16) ? " instruction-fetch" : "",              // bit 4 I/D
        "\n");
    }
    
    Format::to(put, "\n");

    Format::to(put, "rax    ", Hex{f.rax, 16}, "  rbx ", Hex{f.rbx, 16}, "  rcx    ", Hex{f.rcx, 16}, "\n");
    Format::to(put, "rdx    ", Hex{f.rdx, 16}, "  rsi ", Hex{f.rsi, 16}, "  rdi    ", Hex{f.rdi, 16}, "\n");
    Format::to(put, "rbp    ", Hex{f.rbp, 16}, "  r8  ", Hex{f.r8, 16},  "  r9     ", Hex{f.r9, 16},  "\n");
    Format::to(put, "r10    ", Hex{f.r10, 16}, "  r11 ", Hex{f.r11, 16}, "  r12    ", Hex{f.r12, 16}, "\n");
    Format::to(put, "r13    ", Hex{f.r13, 16}, "  r14 ", Hex{f.r14, 16}, "  r15    ", Hex{f.r15, 16}, "\n");
}

} // namespace

[[noreturn]] void Panic::write(const char* msg) {
    begin(msg);
    put(msg);
    put("\n");
    halt();
}

[[noreturn]] void Panic::exception(const InterruptFrame& frame) {
    begin(frame.vector < 32 ? exceptionNames[frame.vector] : "Unknown exception");
    dumpFrame(putChar, frame);
    halt();
}

void Panic::dump(const InterruptFrame& frame) {
    Serial::write("\n");
    dumpFrame(serialPut, frame);
}
