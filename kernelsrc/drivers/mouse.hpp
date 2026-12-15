#pragma once
#include "lib/types.hpp"

namespace Mouse {

struct Event { 
    i32 dx, dy; 
    bool left, right, middle;
};

void init();

void onEvent();
[[nodiscard]] bool poll(Event& out);

} // Mouse