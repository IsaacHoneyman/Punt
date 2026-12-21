#include "interprocess/inter_process.hpp"
#include "cpu/x86.hpp"
#include "drivers/pic.hpp"
#include "inter_process.h"
#include "scheduler/scheduler.hpp"
#include "system_call_codes.h"

i64 InterProcess::send(u64 id, const PuntMessage& msg) {
    InterruptGuard g;
    
    if (Task* t = Scheduler::find(id)) {
        if (!t->mailbox.push(msg)) return PuntMailboxFull;
        Scheduler::unblock(t);
        return PuntNoError;
    }

    return PuntMissingPid;
}

i64 InterProcess::receive(PuntMessage &out, u64 ms) {
    InterruptGuard g;
    Task* t = Scheduler::getCurrent();

    if (!t->mailbox.pop(out)) {
        if (ms == 0) return PuntTimeout;
        u64 now{PIntervalTimer::getTick()};

        Scheduler::block((ms > PUNT_FOREVER - now) ? PUNT_FOREVER : now + ms); // try again in x time 
        if (!t->mailbox.pop(out)) return PuntTimeout;
    }

    return PuntNoError; // we got a message
}