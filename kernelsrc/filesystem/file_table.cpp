#include "filesystem/file_table.hpp"
#include "filesystem/initrd.hpp"
#include "system_call_codes.h"
#include "lib/util.hpp"
#include "bytes.h" // IWYU pragma: export

i64 DescriptorTable::open(const char* path) {
    auto file = Initrd::find(path);
    if (!file) return PuntNoFile;
    for (uint8_t fd = 3; fd < TABLE_SIZE; ++fd) {
        if (table[fd].kind != Descriptor::Kind::Closed) continue;
        table[fd] = {Descriptor::Kind::File, file};
        return fd;
    }

    return PuntTooMany;
}

i64 DescriptorTable::read(u64 fd, void* buf, u64 max) {
    if (fd >= TABLE_SIZE || table[fd].kind != Descriptor::Kind::File)
        return PuntBadFileDescriptor;

    Descriptor& d = table[fd];
    uint64_t cpy = min(max, d.file->size - d.position);
    memcpy(buf, d.file->data + d.position, cpy);
    d.position += cpy;
    return cpy;
}

i64 DescriptorTable::seek(u64 fd, i64 offset, u64 whence) {
    if (whence > PuntSeekEnd) return PuntBadArguments;
    if (fd >= TABLE_SIZE || table[fd].kind != Descriptor::Kind::File)
        return PuntBadFileDescriptor;

    Descriptor& d = table[fd];
    switch (whence) {
        case PuntSeekStart: d.position = offset; break;
        case PuntSeekCurrent: d.position += offset; break;
        case PuntSeekEnd: d.position = d.file->size + offset; break;
    }

    d.position = clamp(static_cast<i64>(d.position), static_cast<i64>(0), static_cast<i64>(d.file->size));
    return d.position;
}

i64 DescriptorTable::close(u64 fd) {
    if (fd >= TABLE_SIZE || table[fd].kind == Descriptor::Kind::Closed) 
        return PuntBadFileDescriptor;
    table[fd].kind = Descriptor::Kind::Closed;
    return PuntNoError;
}

DescriptorTable::Descriptor::Kind DescriptorTable::kind(u64 fd) {
    return fd >= TABLE_SIZE ? Descriptor::Kind::Closed : table[fd].kind;
}
