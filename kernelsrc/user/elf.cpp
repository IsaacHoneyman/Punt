#include "user/elf.hpp"
#include "drivers/serial.hpp"
#include "bytes.h" // IWYU pragma: export

#include "memory/hhdm.hpp"
#include "lib/util.hpp"
#include "memory/memory_layout.hpp"
#include "memory/paging.hpp"
#include "memory/address_space.hpp"

#define invalid(failType, ...) do { Serial::writeF("ELF: ", __VA_ARGS__, "\n"); return failType; } while (false)

namespace {

enum Identity : u8 { Class = 4, Data = 5, Version = 6, OSABI = 7 };
enum FileType : u16 { Relocatable = 1, Executable = 2, Shared = 3, Core = 4 };
static constexpr u16 X86_64 = 0x3E;
static constexpr u8 Magic[4] = { 0x7F, 'E', 'L', 'F' };
    
enum SegmentType : u32 { Load = 1, Dynamic = 2, Interpreter = 3 };
enum SegmentFlag : u32 { Execute = 1, Write = 2, Read = 4 };

const Elf::Header* getHeader(const u8* data, u64 size) {
    if (size < sizeof(Elf::Header)) invalid(nullptr, "size ", size, " is to small");
    
    // identity checks
    if (memcmp(data, Magic, 4) != 0) invalid(nullptr, "magic is invalid");
    if (data[Class] != 2 || data[Data] != 1 || data[Version] != 1 || data[OSABI] != 0) invalid(nullptr, "identity is invalid");

    const Elf::Header* h = reinterpret_cast<const Elf::Header*>(data);
    if (h->type != Executable) invalid(nullptr, "expected executable ELF, got type ", h->type);
    if (h->machine != X86_64) invalid(nullptr, "expected X86_64 program"); // not here buddy
    if (h->version != 1) invalid(nullptr, "expected version 1");
    if (h->progHeaderSize != sizeof(Elf::ProgramHeader)) invalid(nullptr, "invalid program header size");
    if (h->progHeaderNum == 0) invalid(nullptr, "no program to load"); 
    if (h->progHeaderOffset % 8 != 0) invalid(nullptr, "misaligned header"); 
    if (h->progHeaderOffset > size || h->progHeaderNum * sizeof(Elf::ProgramHeader) > size - h->progHeaderOffset) 
        invalid(nullptr, "invalid header position");

    return h;
}

bool validateSegment(const Elf::ProgramHeader& p, u64 size) {
    if (p.memSize == 0) invalid(false, "empty segment");
    if (p.fileSize > p.memSize) invalid(false, "file size larger than size in virtual memory");
    if (p.offset > size || p.fileSize > size - p.offset) invalid(false, "segment data past EOF");
    if (p.addressVirt < PAGE_SIZE) invalid(false, "segment in page 0");
    if (p.memSize > USER_STACK_BOTTOM || p.addressVirt > USER_STACK_BOTTOM - p.memSize) 
        invalid(false, "segment outside user space");
    if (p.addressVirt < SHARED_END && p.addressVirt + p.memSize > SHARED_START)
        invalid(false, "segment overlaps the shared memory window");

    return true;
}

bool programHeadersOverlap(const Elf::ProgramHeader& a, const Elf::ProgramHeader& b) {
    u64 aStart = alignDown(a.addressVirt), aEnd = alignUp(a.addressVirt + a.memSize);
    u64 bStart = alignDown(b.addressVirt), bEnd = alignUp(b.addressVirt + b.memSize);
    return aStart < bEnd && bStart < aEnd;
}

u64 getPageFlags(u32 flags) {
    u64 f = Paging::UserSupervisor;
    if (flags & Write) f |= Paging::ReadWrite;
    if (!(flags & Execute)) f |= Paging::NoExecute; 
    return f;
}

bool loadSegment(u64* pt4, const u8* data, const Elf::ProgramHeader& p) {
    u64 fileEnd = p.addressVirt + p.fileSize;
    for (u64 page{alignDown(p.addressVirt)}; page < alignUp(p.addressVirt + p.memSize); page += PAGE_SIZE) {
        u64 frame = Paging::mapNew(pt4, page, getPageFlags(p.flags));
        if (!frame) invalid(false, "out of memory");
        u64 start = max(page, p.addressVirt), end = min(page + PAGE_SIZE, fileEnd);
        if (start < end) memcpy(Memory::toVirtual<u8>(frame) + (start - page), data + p.offset + (start - p.addressVirt), end - start);
    }
    
    return true;
}

bool mapStack(u64* pt4) {
    for (u64 page{USER_STACK_BOTTOM}; page < USER_STACK_TOP; page += PAGE_SIZE) 
        if (!Paging::mapNew(pt4, page, Paging::UserSupervisor | Paging::ReadWrite | Paging::NoExecute))
            invalid(false, "out of memory for stack");

    return true;
}

const Elf::Header* validate(const u8* data, u64 size) {
    auto h = getHeader(data, size);
    if (!h) return nullptr;
    auto ph = reinterpret_cast<const Elf::ProgramHeader*>(data + h->progHeaderOffset);

    bool found{false}; // found entry
    for (size_t i{0}; i < h->progHeaderNum; ++i) {
        if (ph[i].type == Dynamic || ph[i].type == Interpreter) invalid(nullptr, "requires a dynamic linker");
        if (ph[i].type != Load) continue; // not needed to run properly debugging, exct
        if (!validateSegment(ph[i], size)) return nullptr;

        if ((ph[i].flags & Execute) && h->entry >= ph[i].addressVirt && h->entry - ph[i].addressVirt < ph[i].memSize) 
            found = true;
    }

    if (!found) invalid(nullptr, "entry ", Hex{h->entry}, " not in a valid executable segment");

    for (size_t i{0}; i < h->progHeaderNum; ++i) {
        for (size_t j{i + 1}; j < h->progHeaderNum; ++j) {
            if (ph[i].type != Load || ph[j].type != Load) continue;
            if (programHeadersOverlap(ph[i], ph[j])) invalid(nullptr, "segments ", i, " and ", j, " overlap");
        }
    }

    return h;
}

} // namespace

bool Elf::valid(const u8* data, u64 size) { return validate(data, size); }

u64 Elf::load(const u8* data, u64 size, AddressSpace& space) {
    auto h = validate(data, size);
    if (!h) return 0;
    auto ph = reinterpret_cast<const Elf::ProgramHeader*>(data + h->progHeaderOffset);

    u64* pt4 = space.getRootVirtual();
    if (!mapStack(pt4)) return 0;
    u64 top{0};
    for (size_t i{0}; i < h->progHeaderNum; ++i) {
        if (ph[i].type != Load) continue;
        top = max(top, ph[i].addressVirt + ph[i].memSize);
        if (!loadSegment(pt4, data, ph[i])) return 0;
    }
    space.setHeapStart(alignUp(top));
    return h->entry;
}

#undef invalid
