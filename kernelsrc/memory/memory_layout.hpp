#pragma once
#include "lib/types.hpp"

inline constexpr u64 FRAME_SIZE = 4096;
inline constexpr u64 PAGE_SIZE  = 4096;
inline constexpr u64 PT_ENTRIES = 512;
inline constexpr u64 WORD_BITS  = 64;
inline constexpr u64 BYTE_BITS  = 8;
inline constexpr u64 KIBI_BYTES = 1024;

inline constexpr u64 TEST_VIRT = 0xffffc00000000000; // pt4 index 384
inline constexpr u64 HEAP_START = 0xFFFFE98000000000; // pt4 index 467
inline constexpr u64 HEAP_END = 0xFFFFEA0000000000; // pt4 index 468 (exclusive)
inline constexpr u64 STACK_START = 0xFFFFF00000000000; // pt4 index 480
inline constexpr u64 KERNEL_START = 0xFFFFFFFF80000000; // pt4 index 511
inline constexpr u64 USER_END = 0x0000800000000000; // pt4 index 256 (exclusive)
inline constexpr u64 SHARED_START = 0x0000008000000000; // pt4 index 1
inline constexpr u64 SHARED_END = 0x0000010000000000; // pt4 index 2 (exclusive)
inline constexpr u64 SHARED_REGION_CAP = 64;
inline constexpr u64 DISPLAY_SIZE = KIBI_BYTES * KIBI_BYTES * KIBI_BYTES;
inline constexpr u64 DISPLAY_START = SHARED_END - DISPLAY_SIZE;
inline constexpr u64 KERNEL_RESERVE_FRAMES = 1024; // 4 mib, so kernel can't panic trying to grab memory

inline constexpr u64 USER_STACK_TOP = USER_END - PAGE_SIZE;
inline constexpr u64 USER_STACK_SIZE = 128 * KIBI_BYTES;
inline constexpr u64 USER_STACK_BOTTOM = USER_STACK_TOP - USER_STACK_SIZE;

inline constexpr u64 STACK_SLOT = 64 * KIBI_BYTES;
inline constexpr u64 STACK_SIZE = 16 * KIBI_BYTES;

constexpr u64 alignDown(u64 x, u64 alignment = PAGE_SIZE) { return x & ~u64{alignment - 1}; }
constexpr u64 alignUp(u64 x, u64 alignment = PAGE_SIZE) { return (x + alignment - 1) & ~u64{alignment - 1}; }

constexpr u64 ADDRESS_MASK = ((u64{1} << 40) - 1) << 12;
constexpr u64 PT_SHIFTS[4] = {39, 30, 21, 12};

/* 
0-11 page offset
12-20 pt index
21-29 pt2 index
30-38 pt3 index
39-47 pt4 index
63-48 sign extension 
*/ 

// pt4 = PML4  (bits 47–39, 512 GiB per entry)
// pt3 = PDPT  (bits 38–30,   1 GiB per entry; PAGE_SIZE allowed)
// pt2 = PD    (bits 29–21,   2 MiB per entry; PAGE_SIZE allowed)
// pt1 = PT    (bits 20–12,   4 KiB per entry)