#pragma once

#include <stdint.h>
#include <stddef.h>

typedef int64_t ssize_t;

ssize_t write(int fd, const void* buf, size_t len);
ssize_t read(int fd, void* buf, size_t count);

int getpid(void);
void* sbrk(intptr_t increment); // set break (grow current heap)
