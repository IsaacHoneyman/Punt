#include "boot/limine/limine.h"
#include "boot/module.hpp"
#include "filesystem/initrd.hpp"
#include "kernel/panic.hpp"
#include "kernel/tests/common.hpp"
#include "bytes.h" // IWYU pragma: export

#include "lib/string.hpp"
#include "memory/heap.hpp"
#include "memory/memory_layout.hpp"
#include "user/elf.hpp"

namespace {

constexpr u64 BLOCK = 512;
constexpr u64 NAME = 0, SIZE = 124, TYPE = 156, MAGIC = 257, PREFIX = 345;

struct Archive { const u8* data; u64 size; };

Archive archive(const char* test) {
    const limine_file* m = Module::find("initrd.tar");
    if (!m) Panic::panic(test, ": initrd.tar module missing");
    return {static_cast<const u8*>(m->address), m->size};
}

// count empty files called "f", then the two zero blocks
void buildArchive(u8* buf, usize count) {
    memset(buf, 0, (count + 2) * BLOCK);
    for (usize i{0}; i < count; ++i) {
        u8* h = buf + i * BLOCK;
        h[NAME] = 'f';
        memcpy(h + SIZE, "00000000000", 12);
        h[TYPE] = '0';
        memcpy(h + MAGIC, "ustar\0" "00", 8);
    }
}

} // namespace

void Tests::initrdTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("initrdtest: ", what, " (", Hex{v}, ")"); };

    Archive a = archive("initrdtest");
    if (!Initrd::valid(a.data, a.size)) fail("the real archive is rejected", a.size);

    usize n = Initrd::count();
    if (n == 0) fail("no files loaded", 0);
    if (Initrd::get(n)) fail("get past the end returned a file", n);

    for (usize i{0}; i < n; ++i) {
        const Initrd::File* f = Initrd::get(i);
        if (!f) fail("get returned null inside the count", i);
        usize len = String::len(f->name);
        if (len == 0 || len > 100) fail("bad name length", len);

        u64 offset = f->data - a.data;
        if (f->data < a.data + BLOCK || offset > a.size) fail("data outside the archive", reinterpret_cast<u64>(f->data));
        if (f->size > a.size - offset) fail("data runs past the archive", f->size);
        if (offset % BLOCK) fail("data not block aligned", offset);

        const u8* header = f->data - BLOCK;
        if (memcmp(header + NAME, f->name, len) != 0) fail("name differs from the header before the data", i);
        if (memcmp(header + MAGIC, "ustar", 5) != 0) fail("no header right before the data", i);

        if (Initrd::find(f->name) != f) fail("find by name returned a different entry", i);
    }

    const Initrd::File* program = Initrd::find("usertest.elf");
    if (!program) fail("usertest.elf not found", 0);
    if (memcmp(program->data, "\x7F" "ELF", 4) != 0) fail("usertest.elf data doesn't start with the ELF magic", 0);
    if (!Elf::valid(program->data, program->size)) fail("usertest.elf is not a valid ELF", program->size);

    if (Initrd::find("nope")) fail("found a file that doesn't exist", 0);
    if (Initrd::find("usertest")) fail("find matched a name prefix", 0);
    if (Initrd::find("")) fail("find matched the empty name", 0);

    info("initrdtest: ", n, " files, names, bounds, headers and lookups correct, PASS\n");
}

void Tests::initrdRejectTest() {
    auto fail = [](const char* what, u64 v) { Panic::panic("initrdbad: ", what, " (", v, ")"); };

    Archive a = archive("initrdbad");
    const Initrd::File* first = Initrd::get(0);
    const Initrd::File* last = Initrd::get(Initrd::count() - 1);
    if (!first || !last) fail("no files loaded", 0);
    if (first->data != a.data + BLOCK) fail("first file isn't the first entry", first->data - a.data);
    if (first->size % BLOCK == 0) fail("first file needs padding for the padding check", first->size);
    u64 filesEnd = (last->data - a.data) + alignUp(last->size, BLOCK);
    usize liveCount = Initrd::count();

    u8* copy = static_cast<u8*>(Heap::alloc(a.size));
    if (!copy) fail("no heap for the copy", a.size);

    u64 checked{0};
    auto expect = [&](bool accept, const char* what, auto corrupt, u64 len) {
        memcpy(copy, a.data, a.size);
        corrupt();
        if (Initrd::valid(copy, len) != accept) fail(what, checked);
        ++checked;
    };
    auto reject = [&](const char* what, auto corrupt, u64 len) { expect(false, what, corrupt, len); };
    auto accept = [&](const char* what, auto corrupt, u64 len) { expect(true, what, corrupt, len); };

    accept("unmodified copy rejected", []{}, a.size);
    accept("one end block rejected", []{}, filesEnd + BLOCK);
    accept("type '\\0' file rejected", [&]{ copy[TYPE] = '\0'; }, a.size);
    accept("unknown type not skipped", [&]{ copy[TYPE] = '2'; }, a.size);
    accept("size ending in a space rejected", [&]{ copy[SIZE + 11] = ' '; }, a.size);
    accept("100 character name rejected", [&]{ memset(copy + NAME, 'a', 100); }, a.size);

    reject("empty archive accepted", []{}, 0);
    reject("truncated header accepted", []{}, BLOCK - 1);
    reject("bad magic accepted", [&]{ copy[MAGIC] = 'X'; }, a.size);
    reject("empty size accepted", [&]{ copy[SIZE] = '\0'; }, a.size);
    reject("size digit 8 accepted", [&]{ copy[SIZE + 10] = '8'; }, a.size);
    reject("size char below '0' accepted", [&]{ copy[SIZE + 10] = '/'; }, a.size);
    reject("size byte 0x80 accepted", [&]{ copy[SIZE + 10] = static_cast<u8>(0x80); }, a.size);
    reject("size past the end accepted", [&]{ memcpy(copy + SIZE, "77777777777", 11); }, a.size);
    reject("prefix accepted", [&]{ copy[PREFIX] = 'x'; }, a.size);
    reject("data without its padding accepted", []{}, BLOCK + first->size);
    reject("missing end marker accepted", []{}, filesEnd);

    Heap::free(copy);

    u8* many = static_cast<u8*>(Heap::alloc((Initrd::File::MAX_COUNT + 3) * BLOCK));
    if (!many) fail("no heap for the many file archive", Initrd::File::MAX_COUNT);
    buildArchive(many, Initrd::File::MAX_COUNT);
    if (!Initrd::valid(many, (Initrd::File::MAX_COUNT + 2) * BLOCK)) fail("archive of exactly MAX_FILES rejected", Initrd::File::MAX_COUNT);
    buildArchive(many, Initrd::File::MAX_COUNT + 1);
    if (Initrd::valid(many, (Initrd::File::MAX_COUNT + 3) * BLOCK)) fail("archive over MAX_FILES accepted", Initrd::File::MAX_COUNT + 1);
    checked += 2;
    Heap::free(many);

    if (Initrd::count() != liveCount || !Initrd::find("usertest.elf")) fail("valid changed the loaded file list", Initrd::count());

    info("initrdbad: ", checked, " archives accepted or rejected correctly, file list untouched, PASS\n");
}
