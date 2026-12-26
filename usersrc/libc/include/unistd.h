#pragma once

#include <stdint.h>
#include <stddef.h>

typedef int64_t ssize_t;

ssize_t write(int fd, const void* buf, size_t len);
ssize_t read(int fd, void* buf, size_t count);

int getpid(void);
void* sbrk(intptr_t increment); // set break (grow current heap)

#define SEEK_SET 0 
#define SEEK_CUR 1
#define SEEK_END 2

int open(const char* path);
int64_t lseek(int fd, int64_t offset, int whence);
int close(int fd);
