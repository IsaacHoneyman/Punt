#include <stdlib.h>
#include "system_call.h"
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

__attribute__((noreturn)) void exit(int status) {
    system_call1(PuntExit, status);
    __builtin_unreachable();
}

// --- Heap Stuff ---

static constexpr uint32_t MAGIC = 0xF0EBEEEE;
static constexpr uint64_t ALIGN = 16;
static constexpr uint64_t MIN_GROW = 64 * 1024;

typedef struct {
    uint64_t size; // usable bytes
    uint32_t magic; 
    uint32_t free; // 1 for free, 0 for used
} Block; // 16 bytes alignment

static uint64_t heapStart = 0;
static uint64_t heapEnd = 0;

static Block* first(void) { return (Block*)heapStart; }
static Block* next(Block* b) { return (Block*)((uint8_t*)(b + 1) + b->size); }
static void* dataOf(Block* b) { return b + 1; }
static Block* headerOf(void* p) { return (Block*)(p) - 1; }
static bool inHeap(Block* b) { return (uint64_t)(b) < heapEnd && (uint64_t)(b) >= heapStart; }

static bool grow(uint64_t increment) {
    void* p = sbrk(increment);
    if (p == (void*)-1) return false;
    
    if (heapStart == 0) heapStart = (uint64_t)p;
    heapEnd = (uint64_t)p + increment;

    return true;
}

// Shrinks b to size, turning the leftover into a free block if it can hold a header plus 16 bytes
static void split(Block* b, uint64_t size) {
    if (b->size < size + sizeof(Block) + ALIGN) return;
    Block* rest = (Block*)((uint8_t*)dataOf(b) + size);
    rest->size = b->size - size - sizeof(Block);
    rest->magic = MAGIC;
    rest->free = 1;
    b->size = size;
}

static void mergeFollowing(Block* b) {
    while (inHeap(next(b)) && next(b)->free) b->size += sizeof(Block) + next(b)->size;
}

static Block* checkedHeader(void* p, const char* caller) {
    Block* b = headerOf(p);
    if (((uintptr_t)p & (ALIGN - 1)) || !inHeap(b) || b->magic != MAGIC) {
        printf("%s: invalid pointer %p\n", caller, p);
        exit(134);
    }
    if (b->free) {
        printf("%s: double free of %p\n", caller, p);
        exit(134);
    }
    return b;
}

void* malloc(size_t size) {
    if (size == 0) return NULL;
    if (size > SIZE_MAX - sizeof(Block) - ALIGN) return NULL; 
    size = (size + 15) & ~((uint64_t)15); // align up to 16 bytes

    Block* last = NULL; // the final block, remembered during the walk, so growing can extend it if free
    for (Block* b = first(); inHeap(b); b = next(b)) {
        last = b;
        if (!b->free) continue;

        mergeFollowing(b);
        if (b->size < size) continue;

        split(b, size);
        b->free = 0;
        return dataOf(b);
    }

    bool extendLast = last && last->free;
    uint64_t needed = extendLast ? size - last->size : size + sizeof(Block);
    uint64_t increment = needed > MIN_GROW ? needed : MIN_GROW;

    uint64_t oldEnd = heapEnd;
    if (!grow(increment)) return NULL;

    if (extendLast) {
        last->size += increment;
    } else {
        Block* b = (Block*)oldEnd; 
        if (oldEnd == 0) b = first();
        b->size = increment - sizeof(Block);
        b->magic = MAGIC;
        b->free = 1;
    }
    return malloc(size); // now fits
}

void free(void* p) {
    if (!p) return;
    checkedHeader(p, "free")->free = 1;
}

void* calloc(size_t n, size_t size) {
    if (n != 0 && size > SIZE_MAX / n) return NULL;
    void* p = malloc(n * size);
    if (p) memset(p, 0, n * size);
    return p;
}

void* realloc(void* p, size_t size) {
    if (!p) return malloc(size);
    if (size == 0) {
        free(p);
        return NULL;
    }
    Block* b = checkedHeader(p, "realloc");
    if (size > SIZE_MAX - sizeof(Block) - ALIGN) return NULL;
    size = (size + 15) & ~((uint64_t)15);

    uint64_t oldSize = b->size;
    mergeFollowing(b);
    if (b->size >= size) {
        split(b, size);
        return p;
    }

    void* q = malloc(size);
    if (!q) return NULL; // the old block stays valid, as C requires
    memcpy(q, p, oldSize);
    b->free = 1;
    return q;
}

// --- Conversions ---

long strtol(const char *s, char **end, int base) {
    const char *so = s;

    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\v' || *s == '\f' || *s == '\r') ++s;
    bool negative = false;
    if (*s == '+') { ++s; }
    else if (*s == '-') { ++s; negative = true; }

    unsigned long value = 0;
    bool readDigit = false;
    for (;;) {
        if (*s >= '0' && *s <= '9' && *s - '0' < base) {
            value = value * base + (*s++ - '0');
            readDigit = true;
        }
        else {
            if (*s >= 'a' && *s <= 'z' && *s - 'a' + 10 < base) {
                value = value * base + (*s++ - 'a' + 10);
                readDigit = true;
            }
            else if (*s >= 'A' && *s <= 'Z' && *s - 'A' + 10 < base) {
                value = value * base + (*s++ - 'A' + 10);
                readDigit = true;
            }
            else break;
        }
    }

    if (end) *end = (char*)(readDigit ? s : so);
    return negative ? -value : value;
}

int atoi(const char *s) { return (int)strtol(s, NULL, 10); }

double atof(const char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\v' || *s == '\f' || *s == '\r') ++s;
    bool negative = false;
    if (*s == '+') { ++s; }
    else if (*s == '-') { ++s; negative = true; }

    double value = 0;
    double scale = 1;
    bool seenPoint = false;
    for (; *s; ++s) {
        if (*s >= '0' && *s <= '9') {
            value = value * 10 + *s - '0';
            if (seenPoint) scale *= 10;
        }
        else if (*s == '.' && !seenPoint) {
            seenPoint = true;
        }
        else break; 
    }

    value /= scale;
    return negative ? -value : value;
}

// --- Random ---

static uint64_t rState = 1;

void srand(unsigned seed) { rState = seed; }
int rand(void) { // thank you claude for the bs numbers, close to musl
    rState = rState * 6364136223846793005u + 1442695040888963407u;
    return (int)(rState >> 33);
}

int abs(int x) { return x < 0 ? -x : x; }

int system(const char* command) {
    (void)command;
    return -1;
}

