#include "user/system_call.hpp"
#include "cpu/gdt.hpp"
#include "cpu/x86.hpp"
#include "drivers/pic.hpp"
#include "drivers/serial.hpp"
#include "kernel/console/kernel_console.hpp"
#include "lib/util.hpp"
#include "memory/memory_layout.hpp"
#include "scheduler/scheduler.hpp"
#include "system_call_codes.h"
#include "memory/shared.hpp"
#include "bytes.h" // IWYU pragma: keep

namespace {

bool isUser(u64 address, u64 len) { return address + len >= address && address + len <= USER_END; }

} // namespace

extern "C" void systemCall();

// args: 1=rdi, 2=rsi, 3=rdx, 4=r10, 5=r8, 6=r9, return=rax (c convention)
extern "C" void systemCallDispatch(SystemCall::Frame* frame) {
    i64 code{frame->rax};
    frame->rax = PuntNoError; // ran as expected (when no value is needed)

    switch (code) {
        // Process 
        case PuntExit:
            Serial::writeF("Program ", Scheduler::getCurrent()->id, " exited with code: ", frame->rdi, "\n");
            Scheduler::exit(frame->rdi); break;
        case PuntSleep:
            Scheduler::sleep(frame->rdi); break;
        case PuntYield:
            Scheduler::yield(); break;
        case PuntGetPid:
            frame->rax = Scheduler::getCurrent()->id; break;
        case PuntUptime:
            frame->rax = PIntervalTimer::getTick();
            break;
        // File
        case PuntWrite: { // u64 fd, char* buf, u64 len
            u64 fd = frame->rdi, len = frame->rdx;
            if (fd != 1) { frame->rax = PuntBadFileDescriptor; break; }
            if (!isUser(frame->rsi, len)) { frame->rax = PuntBadAddress; break; }

            char* buf = reinterpret_cast<char*>(frame->rsi);
            for (usize i{0}; i < len; ++i) KernelConsole::write(buf[i]);
            frame->rax = len;
            break;
        }
        case PuntRead: {
            u64 fd = frame->rdi, max = frame->rdx;
            if (fd != 0) { frame->rax = PuntBadFileDescriptor; break; }
            if (!isUser(frame->rsi, max)) { frame->rax = PuntBadAddress; break; }
            if (max == 0) { frame->rax = 0; break; }
            char buf[128];
            u64 iLen = KernelConsole::readLine(buf, 128);
            memcpy(reinterpret_cast<char*>(frame->rsi), buf, min(iLen, max));
            frame->rax = min(iLen, max);
            break;
        }
        // Memory
        case PuntGrowHeap:
            frame->rax = Scheduler::getCurrent()->space->growHeap(frame->rdi);
            break;
        case PuntShareCreate: {
            u64 size{frame->rdi}, addrLoc{frame->rsi};
            if (!isUser(addrLoc, sizeof(u64))) { frame->rax = PuntBadAddress; break; }
            u64 addr;
            i64 result = Shared::create(size, *Scheduler::getCurrent()->space, addr);
            if (result >= 0) *reinterpret_cast<u64*>(addrLoc) = addr;
            frame->rax = result;
            break;
        }
        case PuntShareMap:
            frame->rax = Shared::map(frame->rdi /* id */, *Scheduler::getCurrent()->space); break;
        case PuntShareUnmap:
            frame->rax = Scheduler::getCurrent()->space->unmapShared(frame->rdi /* id */); break;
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