#pragma once
#include "filesystem/initrd.hpp"
namespace Intrid { struct File; }

struct DescriptorTable {
    DescriptorTable() : table{ {Descriptor::Kind::ConsoleIn}, {Descriptor::Kind::ConsoleOut}, {Descriptor::Kind::ConsoleOut} } {}

    struct Descriptor {
        enum class Kind { 
            Closed,     // no read/write (empty slot)
            ConsoleIn,  // read (wait for typed line)
            ConsoleOut, // prints text
            File        // read copies bytes, write TBI
        };

        Kind kind = Kind::Closed;
        const Initrd::File* file = nullptr;
        u64 position{0};
    };

    i64 open(const char* path);
    i64 read(u64 fd, void* buf, u64 max);
    i64 seek(u64 fd, i64 offset, u64 whence);
    i64 close(u64 fd);
    Descriptor::Kind kind(u64 fd);

private:
    static constexpr int TABLE_SIZE = 16;
    Descriptor table[TABLE_SIZE];
};