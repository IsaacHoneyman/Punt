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

typedef struct ProcessInfo {
    uint64_t id;
    uint64_t parentId;
    char state[9];
    uint64_t cpuTicks; // ms
    uint64_t mem;
    uint64_t heap;
    uint8_t mail;
    char name[32];
} ProcessInfo;