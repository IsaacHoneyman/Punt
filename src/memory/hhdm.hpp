#pragma once 
#include "lib/types.hpp"

namespace Memory {

inline u64 hhdmOffset{0}; // virtual address of physical 0

template<typename T = void> 
inline T* toVirtual(u64 phys) { return reinterpret_cast<T*>(phys + hhdmOffset); }
inline u64 toPhysical(const void* virt) { return reinterpret_cast<u64>(virt) - hhdmOffset; }

}