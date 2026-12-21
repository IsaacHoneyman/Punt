#pragma once
#include "lib/types.hpp"

struct PuntMessage;

namespace InterProcess {

i64 send(u64 id, const PuntMessage& msg);
i64 receive(PuntMessage& out, u64 ms);

}