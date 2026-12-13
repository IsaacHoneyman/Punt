#pragma once
#include "lib/types.hpp"

namespace Initrd {

struct File { 
    char name[101]; // 100 + \0, tar limit
    const u8* data;
    u64 size;

    static constexpr usize MAX_COUNT = 64;
};

void init();
bool valid(const u8* data, u64 size); // verifys tar archive
const File* find(const char* name);
const File* get(usize i);
usize count();

}