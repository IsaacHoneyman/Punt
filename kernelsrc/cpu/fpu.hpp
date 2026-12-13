#pragma once

#include "lib/types.hpp"

namespace FloatingPointUnit {

inline constexpr usize SIZE = 512;

void init();
void save(u8* state);
void restore(const u8* state);
void reset(u8* state);

} // FloatingPointUnit