#pragma once
#include "lib/types.hpp"

namespace Heap {

void init(); 
void* alloc(u64 size);
void free(void* ptr);

struct Stats {
    u64 blockCount{};
    u64 usedBytes{}, freeBytes{};
    u64 heapSize{};
};

Stats getHeapInfo();

}

inline void* operator new(usize, void* p) noexcept { return p; }
