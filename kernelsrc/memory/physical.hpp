#pragma once 
#include "lib/types.hpp"

struct limine_memmap_response;

namespace PhysicalMemory {

void init(limine_memmap_response* map); 

u64 allocFrame(bool user = false);
void freeFrame(u64 phys);

u64 getTotalFrames();
u64 getUsedFrames();

} // Physical memory 