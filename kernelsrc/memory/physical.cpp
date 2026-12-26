#include "memory/physical.hpp"
#include "cpu/x86.hpp"
#include "drivers/serial.hpp"
#include "boot/limine/limine.h"
#include "kernel/panic.hpp"
#include "lib/format.hpp"
#include "lib/util.hpp"
#include "memory/hhdm.hpp"
#include "memory/memory_layout.hpp"
#include "bytes.h" // IWYU pragma: export

namespace {

u64 *bitmap, bitmapPhys;
u64 frameCount, wordCount, totalFrames, usedFrames, hint;


void setUsed(u64 frame) {
    bitmap[frame / WORD_BITS] |= u64{1} << (frame % WORD_BITS); 
}

void setFree(u64 frame) {
    bitmap[frame / WORD_BITS] &= ~(u64{1} << (frame % WORD_BITS));   
}

} // namespace

void PhysicalMemory::init(limine_memmap_response *map) {
    static constexpr const char* typeNames[9] = { // from limine memmap
        "Usable", "Reserved", "ACPI Reclaimable", "ACPI NVS", "Bad Memory", 
        "Bootloader Reclaimable", "Executable & Modules", "Framebuffer", "Reserved Mapped"
    };

    u64 highest{0}, bitmapPages{0};
    for (usize i{0}; i < map->entry_count; ++i) { // debug initial physical memory layout
        limine_memmap_entry* e = map->entries[i];
        Serial::writeF(Hex{e->base, 16}, " - ", Hex{e->base + e->length, 16}, " ", e->type < 9 ? typeNames[e->type] : "Unknown", "\n");
        if (e->type == LIMINE_MEMMAP_USABLE) highest = max(highest, e->base + e->length);
    }

    frameCount = highest / FRAME_SIZE;
    wordCount = (frameCount + WORD_BITS - 1) / WORD_BITS; // round up
    bitmapPages = (wordCount * BYTE_BITS + FRAME_SIZE - 1) / FRAME_SIZE; // round up
    Serial::writeF("\nFrame Count: ", frameCount, " Word Count: ", wordCount, " Bitmap Pages: ", bitmapPages, "\n");

    for (usize i{0}; i < map->entry_count; ++i) {
        limine_memmap_entry* e = map->entries[i];
        // check for place to put our bitmap, base is to leave low space free for later
        if (e->type == LIMINE_MEMMAP_USABLE && e->base >= 0x100000 && e->length >= bitmapPages * FRAME_SIZE) {
            bitmapPhys = e->base;
            bitmap = static_cast<u64*>(Memory::toVirtual(bitmapPhys));
            break;
        }
    }

    if (bitmapPhys == 0) Panic::panic("No room for frame bitmap");

    memset(bitmap, 0xFF, wordCount * BYTE_BITS); // mark all used
    for (usize i{0}; i < map->entry_count; ++i) {
        limine_memmap_entry* e = map->entries[i];
        if (e->type == LIMINE_MEMMAP_USABLE) {
            for (usize f{e->base / FRAME_SIZE}; f < (e->base + e->length) / FRAME_SIZE; ++f) {
                setFree(f);
                ++totalFrames;
            }
        } else if (e->type == LIMINE_MEMMAP_EXECUTABLE_AND_MODULES) {
            totalFrames += e->length / FRAME_SIZE;
            usedFrames += e->length / FRAME_SIZE;
        }
    }

    for (usize f{bitmapPhys / FRAME_SIZE}; f < (bitmapPhys / FRAME_SIZE) + bitmapPages; ++f)
        setUsed(f);

    usedFrames += bitmapPages;
    setUsed(0); // never used in practice so doesnt effect counters
}

// Returns 0 upon failure
u64 PhysicalMemory::allocFrame(bool user) {
    InterruptGuard g; // stops interrupts for the duration of the function
    if (user && totalFrames - usedFrames <= KERNEL_RESERVE_FRAMES) return 0;

    for (usize w{hint}; w < wordCount; ++w) {
        if (bitmap[w] == ~u64{0}) continue; // no free frame
        u64 bit = __builtin_ctzll(~bitmap[w]); // lowest 1 position
        setUsed(w * WORD_BITS + bit);
        ++usedFrames;
        hint = w; // every word below hint is full
        return (w * WORD_BITS + bit) * FRAME_SIZE;
    }

    return 0; // out of mem
}

void PhysicalMemory::freeFrame(u64 physical) {
    InterruptGuard g; // stops interrupts for the duration of the function
    u64 frame{physical / FRAME_SIZE};

    if (physical % FRAME_SIZE) 
        Panic::panic("Free frame: unaligned ", Hex{physical, 16});
    if (frame >= frameCount) 
        Panic::panic("Free frame: invalid frame ", Hex{physical, 16});
    if (!((bitmap[frame / WORD_BITS] >> (frame % WORD_BITS)) & 1)) 
        Panic::panic("Free frame: double free ", Hex{physical, 16});
    
    setFree(frame);
    --usedFrames;
    if (frame / WORD_BITS < hint) hint = frame / WORD_BITS;
}

u64 PhysicalMemory::getTotalFrames() { return totalFrames; }
u64 PhysicalMemory::getUsedFrames() { return usedFrames; }