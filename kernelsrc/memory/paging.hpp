#pragma once
#include "lib/types.hpp"

struct limine_executable_address_response;
struct limine_memmap_response;

namespace Paging {

enum Flag : u64 {
    Present = 1,
    ReadWrite = (u64{1} << 1),
    UserSupervisor = (u64{1} << 2),
    PWT = (u64{1} << 3),
    PCD = (u64{1} << 4),
    LargePage = (u64{1} << 7), 
    NoExecute = (u64{1} << 63) 
};

void init(limine_executable_address_response* ea, limine_memmap_response* map);
[[nodiscard]] bool map(u64* pt4, u64 virt, u64 phys, u64 flags);
[[nodiscard]] u64 mapNew(u64* pt4, u64 virt, u64 flags); // maps while creating a new frame
u64 unmap(u64* pt4, u64 virt);
u64 translate(u64* pt4, u64 virt);
u64 flags(u64* pt4, u64 virt); // get flags of a given mapped entry

void setCurrentRootPhysical(u64 root);
u64 getCurrentRootPhysical();
u64* getCurrentRootVirtual(); 

u64 getKernelRootPhysical();
u64* getKernelRootVirtual();

void sealKernelHalf(); // Locks kernel pt4 entries (guarantees all user processes up-to-date) 
bool isKernelHalfSealed();

}

