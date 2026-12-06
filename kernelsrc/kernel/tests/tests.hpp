#pragma once
#include "lib/types.hpp"

namespace Tests {

bool run(const char* name, usize argsLen); // false if name isn't a test command
void help(const char* args, usize argsLen);

} // namespace Tests
