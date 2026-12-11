#pragma once
#include "lib/types.hpp"

class AddressSpace;

namespace Elf {

struct Header {
    u8 identity[16]; // "magic, class (2 = 64bit), data (1 le), version, OS ABI, padding"
    u16 type, machine; 
    u32 version;
    u64 entry, progHeaderOffset, secHeaderOffset;
    u32 flags;
    u16 size;
    u16 progHeaderSize, progHeaderNum;
    u16 secHeaderSize, secHeaderNum;
    u16 secStrHeaderIndex;
};

struct ProgramHeader {
    u32 type;
    u32 flags;
    u64 offset;
    u64 addressVirt;
    u64 addressPhys;
    u64 fileSize; // size on disk 
    u64 memSize; // size in virtual mem
    u64 alignment;
};

static_assert(sizeof(Header) == 64, "incorrect Elf64Header size");
static_assert(sizeof(ProgramHeader) == 56, "incorrect Elf64ProgramHeader size");

bool valid(const u8* data, u64 size);
u64 load(const u8* data, u64 size, AddressSpace& space);

} // Elf