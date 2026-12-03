#pragma once
#include "lib/types.hpp"
#include "memory/stack.hpp"

struct Task {
    using Fn = void();

    enum class State : u8 {
        Ready,
        Running,
        Sleeping,
        Finished
    };

    Task() = default; 
    Task(u64 id, Fn* entry, u64 stackBase);    

    u64 id{0};
    u64 wakeTick{};
    State state{State::Ready};
    u64 rsp{0}; // stack pointer
    Stack stack; // stack it owns
    Task* next{nullptr}; // circular task set
};

extern "C" void switchTo(u64* saveRsp, u64 newRsp);
extern "C" void taskTrampoline();