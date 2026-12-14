#include <unistd.h>
#include "system_call.h"
#include "system_call_codes.h"
#include <stdint.h>

ssize_t write(int fd, const void *buf, size_t len) { 
    return system_call3(PuntWrite, fd, (uint64_t)buf, len); 
}

ssize_t read(int fd, void *buf, size_t count) {
    return system_call3(PuntRead, fd, (uint64_t)buf, count);
}

int getpid() { 
    return system_call0(PuntGetPid); 
}

void* sbrk(intptr_t increment) {
    int64_t result = system_call1(PuntGrowHeap, increment);
    return result < 0 ? (void*)-1 : (void*)(uintptr_t)result;
}
