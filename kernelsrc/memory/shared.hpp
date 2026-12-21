#pragma once
#include "lib/types.hpp"

class AddressSpace;

namespace Shared {

class MemoryObject { // holds 
public:
    MemoryObject(u64 size); // size in bytes
    ~MemoryObject();

    MemoryObject(const MemoryObject& other) = delete;
    MemoryObject& operator=(const MemoryObject& other) = delete;

    bool isValid() const { return id; } // 0 id taken to mean invalid

    u64 getId() const { return id; }
    u16 getPageCount() const { return pageCount; }
    u64 getFrame(u16 id) const { return frames[id]; }
    bool mayMap(u64 pid) const { for (u64 p : allowed) if (p == pid) return true; return false; } // [0] is the creator
private:
    friend void release(MemoryObject*);
    friend i64 create(u64, AddressSpace&, u64&);
    friend i64 map(u64 id, AddressSpace&);
    friend i64 grant(u64 id, u64 pid);

    void aquire() { ++refCount; }
    bool release() { return (--refCount == 0); }

    u64 id{0};
    u16 pageCount, refCount = 0;
    u64* frames;
    u64 allowed[8]{}; // pids that may map it, creator first (pids are never reused)
};

MemoryObject* find(u64 id);
i64 create(u64 size, AddressSpace& space, u64& address);
i64 map(u64 id, AddressSpace& space);
i64 grant(u64 id, u64 pid); // creator only: let pid map the region
void release(MemoryObject* region);

}

