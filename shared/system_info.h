#pragma once
#include <stdint.h>

typedef struct MemoryInfo {
    uint64_t usedBytes;
    uint64_t totalBytes;
} MemoryInfo;

typedef struct FileInfo {
    char name[101];
    uint64_t size;
    bool isProgram;   
} FileInfo;