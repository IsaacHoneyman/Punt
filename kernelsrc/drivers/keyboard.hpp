#pragma once
#include "keys.h"
#include "lib/types.hpp"

namespace Keyboard {

enum class Key : u8 {
#define PUNT_KEY(name, code) name = code,
    PUNT_KEYS(PUNT_KEY)
#undef PUNT_KEY
};

struct Event { Key key; char symbol; bool pressed; bool shift, ctrl, alt; };

void onEvent();
[[nodiscard]] bool poll(Event& out);

bool pressed(Key key);
bool shift();
bool ctrl();
bool alt();
bool capsLock();

} // namespace Keyboard