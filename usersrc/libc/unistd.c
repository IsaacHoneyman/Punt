#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include "system_call.h"
#include "system_call_codes.h"
#include <stdint.h>

int errno;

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

int open(const char* path) { 
    return system_call2(PuntOpen, (uint64_t)path, strlen(path)); 
}

int64_t lseek(int fd, int64_t offset, int whence) {
    return system_call3(PuntSeek, fd, offset, whence);
}

int close(int fd) {
    return system_call1(PuntClose, fd);
}

int mkdir(const char* path, int mode) {
    (void)path, (void)mode;
    return -1;
}
