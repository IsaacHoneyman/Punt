#include "unistd.h"
#include "system_call.h"

ssize_t write(int fd, const void *buf, size_t len) {
    return system_call3(PuntWrite, fd, (uint64_t)buf, len);
}

int getpid() {
    return system_call0(PuntGetPid);
}