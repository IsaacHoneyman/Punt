#pragma once
#include "lib/types.hpp"

class AddressSpace {
public:
    AddressSpace();
    ~AddressSpace();

    AddressSpace(const AddressSpace&) = delete;
    AddressSpace& operator=(const AddressSpace&) = delete;
    AddressSpace(AddressSpace&&) noexcept = delete;
    AddressSpace& operator=(AddressSpace&&) noexcept = delete;

    bool valid() const { return pt4Phys != 0; }

    u64 getRootPhysical() const { return pt4Phys; }
    u64* getRootVirtual() const { return pt4Virt; }
private:
    u64 *pt4Virt;
    u64 pt4Phys;
};