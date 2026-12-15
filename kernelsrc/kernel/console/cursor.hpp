#pragma once
#include "lib/types.hpp"

namespace Cursor {

void init();
void hide();
void show();
void move(i32 dx, i32 dy);
void run();

}