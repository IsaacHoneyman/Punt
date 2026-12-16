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
private:
    friend void release(MemoryObject*);
    friend i64 create(u64, AddressSpace&, u64&);
    friend i64 map(u64 id, AddressSpace&);

    void aquire() { ++refCount; }
    bool release() { return (--refCount == 0); }

    u64 id{0};
    u16 pageCount, refCount = 0;
    u64* frames;
};

MemoryObject* find(u64 id);
i64 create(u64 size, AddressSpace& space, u64& address);
i64 map(u64 id, AddressSpace& space);
void release(MemoryObject* region);

}

