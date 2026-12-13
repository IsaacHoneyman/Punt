#include "user/system_call.hpp"
#include "cpu/gdt.hpp"
#include "cpu/x86.hpp"
#include "drivers/serial.hpp"
#include "kernel/console/kernel_console.hpp"
#include "memory/memory_layout.hpp"
#include "scheduler/scheduler.hpp"
#include "system_call_codes.h"

namespace {

bool isUser(u64 address, u64 len) { return address + len >= address && address + len <= USER_END; }

} // namespace

extern "C" void systemCall();

// args: 1=rdi, 2=rsi, 3=rdx, 4=r10, 5=r8, 6=r9, return=rax (c convention)
extern "C" void systemCallDispatch(SystemCall::Frame* frame) {
    i64 code{frame->rax};
    frame->rax = PuntNoError; // ran as expected (when no value is needed)

    switch (code) {
        case PuntExit:
            Serial::writeF("Program ", Scheduler::getCurrent()->id, " exited with code: ", frame->rdi, "\n");
            Scheduler::exit(); break;
        case PuntSleep:
            Scheduler::sleep(frame->rdi); break;
        case PuntYield:
            Scheduler::yield(); break;
        case PuntGetPid:
            frame->rax = Scheduler::getCurrent()->id; break;
        case PuntWrite: { // u64 fd, char* buf, u64 len
            u64 fd = frame->rdi, len = frame->rdx;
            if (fd != 1) { frame->rax = PuntBadFileDescriptor; break; }
            if (!isUser(frame->rsi, len)) { frame->rax = PuntBadAddress; break; }

            char* buf = reinterpret_cast<char*>(frame->rsi);
            for (usize i{0}; i < len; ++i) KernelConsole::write(buf[i]);
            frame->rax = len;
            break;
        }
        case PuntGrowHeap:
            frame->rax = Scheduler::getCurrent()->space->growHeap(frame->rdi);
            break;
        default:
            frame->rax = PuntNoSystemCall; // error
    }
}
extern "C" u64 systemCallKernelRsp;

void SystemCall::init() {
    MSR::write(MSR::EFER, MSR::read(MSR::EFER) | 1); // enable system calls
    MSR::write(MSR::STAR, (u64{Selector::KERNEL_DATA} << 48 | (u64{Selector::KERNEL_CODE} << 32))); // give kernel CS/SS
    MSR::write(MSR::LSTAR, reinterpret_cast<u64>(&systemCall));
    MSR::write(MSR::SFMASK, 0x47700); // clears TF/IF/DF (c++ ABI expects)/AC
}

void SystemCall::setKernelStack(u64 top) {
    systemCallKernelRsp = top;
}