#include "filesystem/initrd.hpp"
#include "boot/module.hpp"
#include "drivers/serial.hpp"
#include "bytes.h" // IWYU pragma: export

#include "boot/limine/limine.h"
#include "lib/string.hpp"
#include "memory/memory_layout.hpp"

#define invalid(failType, ...) do { Serial::writeF("Initrd: ", __VA_ARGS__, "\n"); return failType; } while (false)

namespace {

constexpr u64 BLOCK_SIZE = 512;

struct UStar { // tar block format, all char arrays as text not integers
    char name[100]; // may not have \0
    char mode[8], uid[8], gid[8]; // ignored
    char size[12]; // octal
    char mtime[12]; // ignored
    char checksum[8];
    char type; 
    char linkName[100]; // ignored
    char magic[6]; // ustar\0
    char version[2]; // 00
    char userName[32], groupName[32]; // ignored
    char deviceMajor[8], deviceMinor[8]; // ignored
    char prefix[155]; // for long paths
    char padding[12];
};

static_assert(sizeof(UStar) == BLOCK_SIZE, "incorrect UStar size");

Initrd::File files[Initrd::File::MAX_COUNT];
usize fileCount;

bool walk(const u8* data, u64 size, Initrd::File* out, usize& count) {
    usize offset{0}; count = 0;
    while (offset <= size) {
        const UStar* h = reinterpret_cast<const UStar*>(data + offset);
        if (size - offset < BLOCK_SIZE) invalid(false, "truncated, no end marker");
        if (h->name[0] == '\0') return true; // end marker
        if (memcmp(h->magic, "ustar", 5) != 0) invalid(false, "invalid magic");

        u64 fileSize{0};
        for (usize i = 0; i < 12; ++i) {
            char c = h->size[i];
            if (c == '\0' || c == ' ') {
                if (i == 0) invalid(false, "invalid size");
                break;
            }
            if (c - '0' > 7 || c - '0' < 0) invalid(false, "invalid size");
            fileSize = fileSize * 8 + (c - '0');
        }

        u64 dataStart = offset + BLOCK_SIZE;
        if (fileSize > size - dataStart) invalid(false, "can't fit file");

        if (h->type == '0' || h->type == '\0') { // file
            if (h->prefix[0] != '\0') invalid(false, "path too long, prefix not supported");
        
            u8 nameSize{0};
            for (usize i = 0; i < 100; ++i) {
                if (h->name[i] == '\0') break;
                ++nameSize;
            }

        if (count == Initrd::File::MAX_COUNT) invalid(false, "too many files");
            if (out) {
                memcpy(out[count].name, h->name, nameSize);
                out[count].name[nameSize] = '\0';
                out[count].data = data + dataStart;
                out[count].size = fileSize;
            }
            ++count;
        }
        else if (h->type == '5') {} // directory, skipped
        else {} // anything else skipped

        u64 padded = alignUp(fileSize, BLOCK_SIZE);
        if (padded > size - dataStart) invalid(false, "block missing padding");
        offset = dataStart + padded;
    }

    invalid(false, "no end marker");
}

} // namespace

void Initrd::init() {
    const limine_file* m = Module::find("initrd.tar");
    if (!m) invalid(, "no initrd.tar module");
    usize n;
    if (!walk(static_cast<u8*>(m->address), m->size, files, n)) return; // bad tar file
    fileCount = n; // only apply on success

    for (usize i = 0; i < fileCount; ++i) {
        File f = files[i];
        Serial::writeF("File ", f.name, 
            " at ", Hex{reinterpret_cast<u64>(f.data), 16}, 
            " of size ", Hex{f.size, 16}, "\n");
    }
}

bool Initrd::valid(const u8 *data, u64 size) {
    usize n;
    return walk(data, size, nullptr, n);
}

const Initrd::File* Initrd::find(const char *name) {
    for (usize i = 0; i < fileCount; ++i) 
        if (String::equals(name, files[i].name)) return &files[i];

    return nullptr;
}

const Initrd::File* Initrd::get(usize i) { return i < fileCount ? &files[i] : nullptr; }

usize Initrd::count() { return fileCount; }

#undef invalid
