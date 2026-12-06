#pragma once 
#include "lib/types.hpp"

namespace User {

[[noreturn]] void startTask();
extern "C" [[noreturn]] void enterUser(u64 rip, u64 rsp, u64 cs, u64 ss);
    
} // user