#include "user/system_call.hpp"
#include "cpu/gdt.hpp"
#include "cpu/x86.hpp"
#include "display.h"
#include "drivers/frame_buffer.hpp"
#include "filesystem/file_table.hpp"
#include "filesystem/initrd.hpp"
#include "memory/hhdm.hpp"
#include "drivers/pic.hpp"
#include "drivers/serial.hpp"
#include "inter_process.h"
#include "interprocess/inter_process.hpp"
#include "kernel/console/kernel_console.hpp"
#include "lib/types.hpp"
#include "lib/util.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "scheduler/scheduler.hpp"
#include "system_call_codes.h"
#include "memory/shared.hpp"
#include "bytes.h" // IWYU pragma: keep
#include "system_info.h"
#include "user/elf.hpp"
#include "user/user.hpp"

namespace {

constexpr u64 REQ_READ_FLAGS = Paging::Present | Paging::UserSupervisor;
constexpr u64 REQ_WRITE_FLAGS = Paging::ReadWrite;

bool isUser(u64 address, u64 len, bool writes) { 
    if (!(address + len >= address && address + len <= USER_END)) return false;
    if (len == 0) return true; // nothing touched

    u64 reqFlags = REQ_READ_FLAGS;
    if (writes) reqFlags |= REQ_WRITE_FLAGS;

    for (u64 page{alignDown(address)}; page <= alignDown(address + len - 1); page += PAGE_SIZE) {
        if ((Paging::flags(Scheduler::getCurrent()->space->getRootVirtual(), page) & reqFlags) != reqFlags)
            return false;   
    }
    return true;
}

} // namespace

extern "C" void systemCall();

// args: 1=rdi, 2=rsi, 3=rdx, 4=r10, 5=r8, 6=r9, return=rax (c convention)
extern "C" void systemCallDispatch(SystemCall::Frame* frame) {
    using Kind = DescriptorTable::Descriptor::Kind;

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
        case PuntSpawn: {
            u64 len{frame->rsi};
            if (len == 0 || len > 255 || !isUser(frame->rdi, len, false)) { frame->rax = PuntBadAddress; break; }
            char line[256]; line[len] = '\0';
            memcpy(line, reinterpret_cast<char*>(frame->rdi), len);
            frame->rax = User::spawn(line, Scheduler::getCurrent()->id);
            break;
        }
        case PuntWait: { // u64 pid, i64* code
            if (!isUser(frame->rsi, sizeof(i64), true)) { frame->rax = PuntBadAddress; break; }
            i64 code;
            frame->rax = Scheduler::wait(frame->rdi, Scheduler::getCurrent()->id, code);
            if (frame->rax == PuntNoError) memcpy(reinterpret_cast<i64*>(frame->rsi), &code, sizeof(i64));
            break;
        }
        case PuntKill: 
            frame->rax = Scheduler::kill(frame->rdi, Scheduler::getCurrent()->id); break;
        case PuntProcessInfo: {
            if (!isUser(frame->rdi, sizeof(ProcessInfo), true)) { frame->rax = PuntBadAddress; break; }
            InterruptGuard g;
            Task* t = Scheduler::getCurrent();
            frame->rax = PuntMissingPid;
            u64 index{0};
            do {
                if (index == frame->rsi) {
                    ProcessInfo pi{.id = t->id, .parentId = t->parentId, .state{}, .cpuTicks = t->cpuTicks,
                    .mem = t->space ? t->space->usedMemory() : 0, .heap = t->space ? t->space->mappedHeap() : 0, 
                    .mail = static_cast<u8>(t->mailbox.count()), .name{} };
                    memcpy(pi.state, t->paddedStateName(), 9);
                    memcpy(pi.name, t->name, 32);
                    memcpy(reinterpret_cast<ProcessInfo*>(frame->rdi), &pi, sizeof(ProcessInfo));
                    frame->rax = PuntNoError;
                    break;
                }
                t = t->next;
                ++index;
            } while (t != Scheduler::getCurrent());

            break;
        }
        // File
        case PuntWrite: { // u64 fd, char* buf, u64 len
            u64 fd = frame->rdi, len = frame->rdx;
            if (Scheduler::getCurrent()->descriptors.kind(fd) != Kind::ConsoleOut) 
                { frame->rax = PuntBadFileDescriptor; break; }
            if (!isUser(frame->rsi, len, false)) { frame->rax = PuntBadAddress; break; }

            char* buf = reinterpret_cast<char*>(frame->rsi);
            for (usize i{0}; i < len; ++i) KernelConsole::write(buf[i]);
            frame->rax = len;
            break;
        }
        case PuntRead: {
            u64 fd = frame->rdi, max = frame->rdx;
            if (!isUser(frame->rsi, max, true)) { frame->rax = PuntBadAddress; break; }
            if (max == 0) { frame->rax = 0; break; }
            switch (Scheduler::getCurrent()->descriptors.kind(fd)) {
                case Kind::ConsoleIn: {
                    char buf[128];
                    u64 iLen = KernelConsole::readLine(buf, 128);
                    memcpy(reinterpret_cast<char*>(frame->rsi), buf, min(iLen, max));
                    frame->rax = min(iLen, max);
                    break;
                }
                case Kind::File: {
                    frame-> rax = Scheduler::getCurrent()->descriptors.read(
                        fd, reinterpret_cast<char*>(frame->rsi), max);
                    break;
                }
                default:
                    frame->rax = PuntBadFileDescriptor; break;
            }
            break;
        }
        case PuntOpen: {
            u64 len{frame->rsi};
            if (len == 0 || len > 100 || !isUser(frame->rdi, len, false)) 
                { frame->rax = PuntBadAddress; break; }
            char path[101]; path[len] = '\0';
            memcpy(path, reinterpret_cast<char*>(frame->rdi), len);
            frame->rax = Scheduler::getCurrent()->descriptors.open(path);
            break;
        }
        case PuntSeek: {
            frame->rax = Scheduler::getCurrent()->descriptors.seek(
                frame->rdi, frame->rsi, frame->rdx);
            break;
        }
        case PuntClose: {
            frame->rax = Scheduler::getCurrent()->descriptors.close(frame->rdi);
            break;
        }
        case PuntFileInfo: {
            if (!isUser(frame->rdi, sizeof(FileInfo), true)) { frame->rax = PuntBadAddress; break; }
            const Initrd::File* file = Initrd::get(frame->rsi);
            if (!file) {frame->rax = PuntNoFile; break; }
            FileInfo f{.name{}, .size = file->size, .isProgram = Elf::valid(file->data, file->size) };
            memcpy(f.name, file->name, 101);
            memcpy(reinterpret_cast<FileInfo*>(frame->rdi), f.name, sizeof(FileInfo));
            break;
        }
        // Memory
        case PuntGrowHeap:
            frame->rax = Scheduler::getCurrent()->space->growHeap(frame->rdi);
            break;
        case PuntShareCreate: {
            u64 size{frame->rdi}, addrLoc{frame->rsi};
            if (!isUser(addrLoc, sizeof(u64), true)) { frame->rax = PuntBadAddress; break; }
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
        case PuntShareGrant:
            frame->rax = Shared::grant(frame->rdi /* id */, frame->rsi /* pid */); break;
        case PuntMemoryInfo:
            if (!isUser(frame->rdi, sizeof(MemoryInfo), true)) { frame->rax = PuntBadAddress; break; }
            *(reinterpret_cast<MemoryInfo*>(frame->rdi)) = 
                {.usedBytes = PhysicalMemory::getUsedFrames() * PAGE_SIZE, 
                .totalBytes = PhysicalMemory::getTotalFrames() * PAGE_SIZE };
            break; 
        // IPC
        case PuntSend: {
            u64 pid{frame->rdi};
            if (!isUser(frame->rsi, sizeof(PuntMessage), false)) { frame->rax = PuntBadAddress; break; }
            PuntMessage msg;
            memcpy(&msg, reinterpret_cast<char*>(frame->rsi), sizeof(PuntMessage));
            if (msg.type >= PUNT_IPC_CODES) {frame->rax = PuntBadType; break; } 
            msg.senderPid = Scheduler::getCurrent()->id;
            frame->rax = InterProcess::send(pid, msg);
            break;
        }
        case PuntReceive: {
            if (!isUser(frame->rdi, sizeof(PuntMessage), true)) { frame->rax = PuntBadAddress; break; }
            PuntMessage msg;
            i64 result = InterProcess::receive(msg, frame->rsi);
            if (result == PuntNoError) memcpy(reinterpret_cast<char*>(frame->rdi), &msg, sizeof(PuntMessage));
            frame->rax = result;
            break;
        }
        // Graphics
        case PuntClaimDisplay: {
            if (!isUser(frame->rdi, sizeof(PuntDisplay), true)) { frame->rax = PuntBadAddress; break; }
            FrameBuffer& buf = FrameBuffer::get();
            if (!buf.tryClaim(Scheduler::getCurrent()->id)) { frame->rax = PuntTooMany; break; }
            frame->rax = Scheduler::getCurrent()->space->mapDisplay(Memory::toPhysical(buf.address), buf.pitch * buf.height);
            if (frame->rax < 0) {
                buf.freeClaim();
                break;
            }
            PuntDisplay d{ (u64)frame->rax, buf.width, buf.height, buf.pitch };
            memcpy(reinterpret_cast<char *>(frame->rdi), &d, sizeof(PuntDisplay));
            frame->rax = PuntNoError;
            break;
        }
        case PuntDisplayOwner:
            frame->rax = FrameBuffer::get().getOwnerPid(); break;
        default:
            frame->rax = PuntNoSystemCall; // error
    }
    if (Scheduler::getCurrent()->killed) Scheduler::exit(PuntKilled);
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