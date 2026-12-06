#pragma once
#include "lib/types.hpp"

// selector = byte offset of an entry in the GDT (index * 8); | 3 = request ring 3
namespace Selector {

constexpr u16 NULL_SEL = 0x00;
constexpr u16 KERNEL_CODE = 0x08;
constexpr u16 KERNEL_DATA = 0x10;
constexpr u16 USER_DATA = 0x18 | 3;
constexpr u16 USER_CODE = 0x20 | 3;
constexpr u16 TSS = 0x28;

static_assert(KERNEL_DATA == KERNEL_CODE + 8, "syscall loads SS = CS + 8: kernel data must be the GDT entry after kernel code");
static_assert(USER_CODE == USER_DATA + 8, "sysret loads CS = SS + 8: user code must be the GDT entry after user data");

} // namespace Selector

using SegmentDescriptor = u64;

namespace GlobalDescriptorTable {
    void init();
    void setUserEntryStack(u64 top);
} // GlobalDescriptorTable