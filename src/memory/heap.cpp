#include "memory/heap.hpp"
#include "kernel/panic.hpp"
#include "lib/util.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/physical.hpp"
#include "cpu/x86.hpp"

namespace {

constexpr u32 MAGIC{0xF0EBEEEE};
constexpr u64 ALIGN{16};
constexpr u64 MIN_GROW = 64 * KIBI_BYTES; // 64 KiB chunks

struct Block {
    u64 size; // usable bytes
    u32 magic;
    u32 free; // 1 for free, 0 for used
};

u64 heapEnd = HEAP_START;

Block* first() { return reinterpret_cast<Block*>(HEAP_START); }
Block* next(Block* b) { return reinterpret_cast<Block*>(reinterpret_cast<u8*>(b + 1) + b->size);}
void* dataOf(Block* b) { return b + 1; }
Block* headerOf(void* p) { return static_cast<Block*>(p) - 1; }
bool inHeap(Block* b) { return reinterpret_cast<u64>(b) < heapEnd && reinterpret_cast<u64>(b) >= HEAP_START; }

bool grow(u64 bytes) {
    bytes = max(alignUp(bytes), MIN_GROW);
    u64 start{heapEnd};
    bool complete{true};
    for (size_t f = 0; f < bytes / PAGE_SIZE; ++f) {
        if (heapEnd + PAGE_SIZE > HEAP_END) { complete = false; break; }
        u64 frame = PhysicalMemory::allocFrame();
        if (frame == 0) { complete = false; break; } // out of RAM
        if (!Paging::map(Paging::getKernelRootVirtual(), heapEnd, frame, Paging::READ_WRITE | Paging::NO_EXECUTE)) {
            PhysicalMemory::freeFrame(frame);
            complete = false; // out of RAM for page tables
            break;
        }
        heapEnd += PAGE_SIZE;
    }

    if (heapEnd == start) return false;

    // Cover whatever was was grown as a free pointer
    Block* b = reinterpret_cast<Block*>(start);
    b->size = heapEnd - start - sizeof(Block);
    b->magic = MAGIC;
    b->free = 1;

    return complete;
}

} // namespace

void Heap::init() {
    if (!grow(MIN_GROW)) Panic::panic("Heap: can't create initial heap");
}

void* Heap::alloc(u64 size) {
    InterruptGuard g; // stops interrupts for the duration of the function
    if (size == 0 || size >= HEAP_END - HEAP_START) return nullptr;
    size = (size + 15) & ~u64{15}; // align to 16 bytes (some computers need this)
    for (Block* b = first(); inHeap(b); b = next(b)) {
        if (!b->free) continue;
        while (inHeap(next(b)) && next(b)->free) b->size += sizeof(Block) + next(b)->size; // merge
        if (b->size < size) continue;

        if (b->size >= size + sizeof(Block) + ALIGN) { // can split
            Block* rest = reinterpret_cast<Block*>(static_cast<u8*>(dataOf(b)) + size);
            rest->size = b->size - size - sizeof(Block);
            rest->magic = MAGIC;
            rest->free = 1;
            b->size = size;
        }

        b->free = 0;
        return dataOf(b);
    }
    
    if (!grow(size + sizeof(Block))) return nullptr;
    return alloc(size); // try again
}

void Heap::free(void *ptr) {
    InterruptGuard g; // stops interrupts for the duration of the function
    if (ptr == nullptr) return;
    Block* b = headerOf(ptr);
    if (reinterpret_cast<u64>(ptr) & 0xF)
        Panic::panic("Heap: unaligned free ", Hex{reinterpret_cast<u64>(ptr), 16}); 
    if (!inHeap(b) || b->magic != MAGIC) 
        Panic::panic("Heap: bad free or corrupted header ", Hex{reinterpret_cast<u64>(ptr), 16});
    if (b->free)
        Panic::panic("Heap: double free ", Hex{reinterpret_cast<u64>(ptr), 16});
    b->free = 1;
}

Heap::Stats Heap::getHeapInfo() {
    InterruptGuard g; // stops interrupts for the duration of the function
    Heap::Stats s{};
    for (Block* b = first(); inHeap(b); b = next(b)) {
        ++s.blockCount;
        s.heapSize += b->size + sizeof(Block);
        if (b->free) s.freeBytes += b->size;
        else s.usedBytes += b->size;
    }
    return s;
}

void* operator new(size_t n) { 
    void* p = Heap::alloc(n); 
    if (!p) Panic::panic("New: out of memory"); 
    return p; 
}

void* operator new[](size_t n) { return operator new(n); }
void operator delete(void* p) noexcept           { Heap::free(p); }
void operator delete[](void* p) noexcept         { Heap::free(p); }
void operator delete(void* p, size_t) noexcept   { Heap::free(p); }  
void operator delete[](void* p, size_t) noexcept { Heap::free(p); }
