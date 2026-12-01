#include "memory/physical.hpp"
#include "drivers/serial.hpp"
#include "boot/limine.h"
#include "kernel/panic.hpp"
#include "lib/format.hpp"
#include "lib/util.hpp"
#include "memory/hhdm.hpp"
#include "lib/mem.hpp"

namespace {

u64 *bitmap, bitmapPhys;
u64 frameCount, wordCount, totalFrames, usedFrames, hint;

constexpr u64 FRAME_SIZE = 4096, WORD_SIZE = 64;

void setUsed(u64 frame) {
    bitmap[frame / WORD_SIZE] |= 1ull << (frame % WORD_SIZE); 
}

void setFree(u64 frame) {
    bitmap[frame / WORD_SIZE] &= ~(1ull << (frame % WORD_SIZE));   
}

} // namespace

void PhysicalMemory::init(limine_memmap_response *map) {
    static constexpr const char* typeNames[9] = { // from limine memmap
        "Usable", "Reserved", "ACPI Reclaimable", "ACPI NVS", "Bad Memory", 
        "Bootloader Reclaimable", "Executable & Modules", "Framebuffer", "Reserved Mapped"
    };

    u64 highest{0}, bitmapPages{0};
    for (size_t i{0}; i < map->entry_count; ++i) { // debug inital physical memory layout
        limine_memmap_entry* e = map->entries[i];
        serialWriteF(Hex{e->base, 16}, " - ", Hex{e->base + e->length, 16}, " ", e->type < 9 ? typeNames[e->type] : "Unknown", "\n");
        if (e->type == LIMINE_MEMMAP_USABLE) highest = max(highest, e->base + e->length);
    }

    frameCount = highest / FRAME_SIZE;
    wordCount = (frameCount + WORD_SIZE - 1) / WORD_SIZE; // round up
    bitmapPages = (wordCount * 8 + FRAME_SIZE - 1) / FRAME_SIZE; // round up
    serialWriteF("\nFrame Count: ", frameCount, " Word Count: ", wordCount, " Bitmap Pages: ", bitmapPages, "\n");

    for (size_t i{0}; i < map->entry_count; ++i) {
        limine_memmap_entry* e = map->entries[i];
        // check for place to put our bitmap, base is to leave low space free for later
        if (e->type == LIMINE_MEMMAP_USABLE && e->base >= 0x100000 && e->length >= bitmapPages * FRAME_SIZE) {
            bitmapPhys = e->base;
            bitmap = static_cast<u64*>(Memory::toVirtual(bitmapPhys));
            break;
        }
    }

    if (bitmapPhys == 0) Panic::panic("No room for frame bitmap");

    memset(bitmap, 0xFF, wordCount * 8); // mark all used
    for (size_t i{0}; i < map->entry_count; ++i) {
        limine_memmap_entry* e = map->entries[i];
        if (e->type == LIMINE_MEMMAP_USABLE) {
            for (size_t f{e->base / FRAME_SIZE}; f < (e->base + e->length) / FRAME_SIZE; ++f) {
                setFree(f);
                ++totalFrames;
            }
        }
    }

    for (size_t f{bitmapPhys / FRAME_SIZE}; f < (bitmapPhys / FRAME_SIZE) + bitmapPages; ++f)
        setUsed(f);

    usedFrames = bitmapPages;
    setUsed(0); // never used in practice so doesnt effect counters
}

u64 PhysicalMemory::allocFrame() {
    for (size_t w{hint}; w < wordCount; ++w) {
        if (bitmap[w] == ~0ull) continue; // no free frame
        u64 bit = __builtin_ctzll(~bitmap[w]); // lowest 1 position
        setUsed(w * WORD_SIZE + bit);
        ++usedFrames;
        hint = w; // every word below hint is full
        return (w * WORD_SIZE + bit) * FRAME_SIZE;
    }

    return 0; // out of mem
}

void PhysicalMemory::freeFrame(u64 physical) {
    u64 frame{physical / FRAME_SIZE};

    if (physical % FRAME_SIZE) 
        Panic::panic("Free frame: unaligned ", Hex{physical, 16});
    if (frame >= frameCount) 
        Panic::panic("Free frame: invalid frame ", Hex{physical, 16});
    if (!((bitmap[frame / WORD_SIZE] >> (frame % WORD_SIZE)) & 1)) 
        Panic::panic("Free frame: double free ", Hex{physical, 16});
    
    setFree(frame);
    --usedFrames;
    if (frame / WORD_SIZE < hint) hint = frame / WORD_SIZE;
}

u64 PhysicalMemory::getTotalFrames() { return totalFrames; }
u64 PhysicalMemory::getUsedFrames() { return usedFrames; }