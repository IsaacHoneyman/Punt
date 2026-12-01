#pragma once 
#include "lib/types.hpp"

namespace Memory {

inline u64 hhdmOffset{0}; // virtual address of physical 0

template<typename T = void> 
inline T* toVirtual(u64 physical) { return reinterpret_cast<T*>(physical + hhdmOffset); }
inline u64 toPhysical(const void* virt) { return reinterpret_cast<u64>(virt) - hhdmOffset; }

}