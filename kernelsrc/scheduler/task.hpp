#pragma once
#include "cpu/fpu.hpp"
#include "filesystem/file_table.hpp"
#include "inter_process.h"
#include "lib/ring_buffer.hpp"
#include "lib/types.hpp"
#include "memory/address_space.hpp"
#include "memory/stack.hpp"

struct Task {
    using Fn = void();

    enum class State : u8 {
        Ready,
        Running,
        Sleeping,
        Blocked,
        Finished,
        Zombie
    };

    Task() = default; 
    Task(u64 id, Fn* entry, u64 stackBase);    
    ~Task();

    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    Task(Task&&) noexcept = delete;
    Task& operator=(Task&&) noexcept = delete;

    char name[32]{};
    u64 cpuTicks{};

    u64 id{0};
    u64 wakeTick{};
    State state{State::Ready};

    u64 rsp{0}; // stack pointer
    Stack stack; // stack it owns

    i64 exitCode{};
    bool waited{false}; // someone wants it exit code before its freeded
    bool killed{false}; // killed, can only be done by parent

    AddressSpace* space{nullptr};
    u64 userEntry{0}, userInitialRsp{0}; // only read once at start

    u64 parentId{0};
    RingBuffer<PuntMessage, 16> mailbox; // dont touch directly, requires interrupt guard

    Task* next{nullptr}; // circular task set

    DescriptorTable descriptors;

    alignas(16) u8 fpuState[FloatingPointUnit::SIZE]; // floating point registers

    bool isValid() const { return stack.valid() && (!space || space->valid()); } // nullptr is okay (i.e. kernel)
    const char* paddedStateName() const {
        switch (state) {
            case Task::State::Ready:    return "ready   ";
            case Task::State::Running:  return "running ";
            case Task::State::Sleeping: return "sleeping";
            case Task::State::Blocked:  return "blocked ";
            case Task::State::Finished: return "finished";
            case Task::State::Zombie:   return "zombie  ";
        }
        return "unknown ";
    }
};

extern "C" void switchTo(u64* saveRsp, u64 newRsp);
extern "C" void taskTrampoline();