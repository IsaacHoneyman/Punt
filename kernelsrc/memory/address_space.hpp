#pragma once
#include "lib/types.hpp"
#include "memory/memory_layout.hpp"

namespace Shared { class MemoryObject; }

class AddressSpace {
public:
    AddressSpace();
    ~AddressSpace();

    AddressSpace(const AddressSpace&) = delete;
    AddressSpace& operator=(const AddressSpace&) = delete;
    AddressSpace(AddressSpace&&) noexcept = delete;
    AddressSpace& operator=(AddressSpace&&) noexcept = delete;

    bool valid() const { return pt4Phys != 0; }

    u64 getRootPhysical() const { return pt4Phys; }
    u64* getRootVirtual() const { return pt4Virt; }

    void setHeapStart(u64 start); // init empty heap
    i64 growHeap(u64 increment);
    u64 mappedHeap() const { return heapMapped - heapStart; };
    u64 usedMemory() const;

    i64 mapDisplay(u64 phys, u64 size);
    bool isDisplayOwner() const { return displayPages != 0; }

    i64 mapShared(Shared::MemoryObject& region);
    i64 unmapShared(u64 id);
private:
    u64 *pt4Virt;
    u64 pt4Phys;

    u64 heapStart{0};
    u64 heapEnd{0};
    u64 heapMapped{0}; // top of mapped heap

    u64 displayPages{0};

    u64 sharedNext{SHARED_START};
    struct { Shared::MemoryObject* region; u64 address; } sharedRegions[SHARED_REGION_CAP]{};
};