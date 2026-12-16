#include <punt.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "system_call_codes.h"

static volatile struct {
    char magic[8];
    uint32_t done, checks, failures, firstFailure;
} report __attribute__((aligned(8))) = {{'P', 'U', 'N', 'T', 'L', 'I', 'B', 'C'}, 0, 0, 0, 0};

static void check(bool ok, const char* what) {
    ++report.checks;
    if (ok) return;
    if (!report.failures) report.firstFailure = report.checks;
    ++report.failures;
    printf("libctest: FAIL check %u: %s\n", (unsigned)report.checks, what);
}

static char buf[256];

static void format(const char* expected, int returned) {
    check(strcmp(buf, expected) == 0 && returned == (int)strlen(expected), expected);
}

static int sign(int x) { return (x > 0) - (x < 0); }

static void printfChecks(void) {
    format("hi", snprintf(buf, sizeof buf, "hi"));
    format("0 -1 -2147483648", snprintf(buf, sizeof buf, "%d %i %d", 0, -1, INT32_MIN));
    format("-9223372036854775808", snprintf(buf, sizeof buf, "%ld", INT64_MIN));
    format("18446744073709551615", snprintf(buf, sizeof buf, "%llu", (unsigned long long)UINT64_MAX));
    format("4294967295", snprintf(buf, sizeof buf, "%u", UINT32_MAX));
    format("ff FF 0xff 17", snprintf(buf, sizeof buf, "%x %X %#x %o", 255, 255, 255, 15));
    format("0x1234", snprintf(buf, sizeof buf, "%p", (void*)0x1234));
    format("   42|42   |-0042|00042", snprintf(buf, sizeof buf, "%5d|%-5d|%05d|%05d", 42, 42, -42, 42));
    format("+5  5", snprintf(buf, sizeof buf, "%+d %*d", 5, 2, 5));
    format("(null)", snprintf(buf, sizeof buf, "%s", (char*)NULL));
    format("ab|  abc|abc  ", snprintf(buf, sizeof buf, "%.2s|%5s|%-5s", "abcdef", "abc", "abc"));
    format("007", snprintf(buf, sizeof buf, "%.3d", 7));
    format("x%", snprintf(buf, sizeof buf, "%c%%", 'x'));
    format("123", snprintf(buf, sizeof buf, "%zu", (size_t)123));
    format("-1 255", snprintf(buf, sizeof buf, "%hhd %hhu", 255, 255));
    format("0x00ff|0", snprintf(buf, sizeof buf, "%#06x|%#x", 255, 0));
    format("|", snprintf(buf, sizeof buf, "%.0d|", 0));
    format(" 5|+5", snprintf(buf, sizeof buf, "% d|%+d", 5, 5));
    format("7   |", snprintf(buf, sizeof buf, "%-*d|", -4, 7));
    format("abc", snprintf(buf, sizeof buf, "%.*s", 3, "abcdef"));
    format("1010 0b1010 0B1010 0", snprintf(buf, sizeof buf, "%b %#b %#B %#b", 10, 10, 10, 0));
    format("0b00000101", snprintf(buf, sizeof buf, "%#010b", 5));
    format("1111111111111111111111111111111111111111111111111111111111111111", snprintf(buf, sizeof buf, "%lb", (unsigned long)UINT64_MAX));
    format("0 010", snprintf(buf, sizeof buf, "%#o %#o", 0, 8));
    format("-5 -300", snprintf(buf, sizeof buf, "%hd %d", -5, -300));

    // these formats are deliberately ones the compiler's format checker objects to
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat"
#pragma clang diagnostic ignored "-Wformat-invalid-specifier"
    format("%q", snprintf(buf, sizeof buf, "%q"));
    format("ab%", snprintf(buf, sizeof buf, "ab%"));
#pragma clang diagnostic pop

    char small[8];
    int r = snprintf(small, sizeof small, "%s", "hello world");
    check(r == 11 && strcmp(small, "hello w") == 0, "snprintf truncates, terminates and returns the full length");
    check(snprintf(NULL, 0, "%d", 12345) == 5, "snprintf(NULL, 0) returns the length");
    small[0] = 'x';
    check(snprintf(small, 1, "abc") == 3 && small[0] == '\0', "snprintf size 1 writes only the terminator");
    char unterminated[4] = {'a', 'b', 'c', 'd'};
    format("abcd", snprintf(buf, sizeof buf, "%.4s", unterminated));
}

static void stringChecks(void) {
    check(strlen("") == 0 && strlen("hello") == 5, "strlen");
    check(strcmp("abc", "abc") == 0, "strcmp equal");
    check(sign(strcmp("abc", "abd")) == -1 && sign(strcmp("abd", "abc")) == 1, "strcmp order");
    check(sign(strcmp("ab", "abc")) == -1 && sign(strcmp("abc", "ab")) == 1, "strcmp prefix sorts first");
    check(sign(strcmp("\xE9", "a")) == 1, "strcmp compares as unsigned char");
    check(strncmp("abcX", "abcY", 3) == 0 && sign(strncmp("abcX", "abcY", 4)) == -1, "strncmp stops at n");
    check(strncmp("a", "b", 0) == 0, "strncmp n == 0");
    check(strncmp("ab", "ab", 100) == 0, "strncmp stops at the terminator");
    check(sign(strncmp("\xE9", "a", 1)) == 1, "strncmp compares as unsigned char");
    char fixedA[4] = {'W', 'A', 'L', 'L'}, fixedB[4] = {'W', 'A', 'L', 'L'};
    check(strncmp(fixedA, fixedB, 4) == 0, "strncmp on unterminated arrays");

    char dst[16];
    check(strcpy(dst, "copy me") == dst && strcmp(dst, "copy me") == 0, "strcpy copies and returns dst");
    const char* s = "hello";
    check(strchr(s, 'l') == s + 2, "strchr finds the first match");
    check(strchr(s, 'z') == NULL, "strchr misses");
    check(strchr(s, '\0') == s + 5, "strchr finds the terminator");
    check(strchr("a\xE9z", 0xE9) != NULL, "strchr converts c to char");

    unsigned char m[16];
    check(memset(m, 0x1FF, sizeof m) == m && m[0] == 0xFF && m[15] == 0xFF, "memset uses the low byte");
    for (int i = 0; i < 16; ++i) m[i] = (unsigned char)i;
    memmove(m + 2, m, 8);
    check(m[2] == 0 && m[9] == 7, "memmove forward overlap");
    for (int i = 0; i < 16; ++i) m[i] = (unsigned char)i;
    memmove(m, m + 2, 8);
    check(m[0] == 2 && m[7] == 9, "memmove backward overlap");
    check(memcmp("abc", "abc", 3) == 0 && sign(memcmp("\x01", "\xFF", 1)) == -1, "memcmp unsigned order");
    check(memcmp("a", "b", 0) == 0, "memcmp n == 0");
    unsigned char c[8];
    check(memcpy(c, "1234567", 8) == c && memcmp(c, "1234567", 8) == 0, "memcpy");
}

static void heapChecks(void) {
    void* end = sbrk(0);
    check(end != (void*)-1 && ((uintptr_t)end & 0xFFF) == 0, "sbrk(0) gives a page-aligned heap start");
    check(sbrk(-4096) == (void*)-1, "sbrk rejects shrinking");
    check(sbrk((intptr_t)1 << 62) == (void*)-1, "sbrk rejects an oversized request");
    check(sbrk(0) == end, "rejected sbrk left the end alone");

    check(malloc(0) == NULL, "malloc(0) returns NULL");
    check(malloc(SIZE_MAX) == NULL && malloc(SIZE_MAX - 8) == NULL, "malloc overflow returns NULL");

    static unsigned char* blocks[100];
    static size_t sizes[100];
    bool aligned = true, intact = true;
    for (int i = 0; i < 100; ++i) {
        sizes[i] = (size_t)(i * 37 % 900) + 1;
        if (i == 50) sizes[i] = 200000; // more than one grow chunk
        blocks[i] = malloc(sizes[i]);
        if (!blocks[i]) { check(false, "malloc returned NULL"); return; }
        aligned &= ((uintptr_t)blocks[i] & 15) == 0;
        memset(blocks[i], i, sizes[i]);
    }
    for (int i = 0; i < 100; ++i)
        for (size_t j = 0; j < sizes[i]; ++j) intact &= blocks[i][j] == (unsigned char)i;
    check(aligned, "malloc pointers are 16-byte aligned");
    check(intact, "malloc blocks don't overlap");
    check((uintptr_t)blocks[0] >= (uintptr_t)end && (uintptr_t)sbrk(0) > (uintptr_t)blocks[99], "blocks sit inside the heap");
    for (int i = 0; i < 100; ++i) free(blocks[i]);
    free(NULL);

    char* a = malloc(100);
    free(a);
    check(malloc(64) == a, "a freed block is reused");
    char* d = malloc(48);
    char* e = malloc(48);
    char* f = malloc(48);
    free(d);
    free(e);
    check(malloc(96) == d, "adjacent free blocks merge");
    free(f);

    unsigned char* dirty = malloc(256);
    memset(dirty, 0xAB, 256);
    free(dirty);
    unsigned char* zeroed = calloc(64, 4);
    bool allZero = zeroed != NULL;
    for (int i = 0; zeroed && i < 256; ++i) allZero &= zeroed[i] == 0;
    check(allZero, "calloc zeroes reused memory");
    check(calloc(SIZE_MAX / 2, 4) == NULL, "calloc catches n * size overflow");
    free(zeroed);

    char* r = malloc(32);
    for (int i = 0; i < 32; ++i) r[i] = (char)i;
    char* grown = realloc(r, 5000);
    bool kept = grown != NULL;
    for (int i = 0; grown && i < 32; ++i) kept &= grown[i] == (char)i;
    check(kept, "realloc keeps the contents when growing");
    check(realloc(grown, 16) == grown, "realloc shrinks in place");
    char* fresh = realloc(NULL, 40);
    check(fresh != NULL, "realloc(NULL) acts as malloc");
    check(realloc(fresh, 0) == NULL, "realloc(p, 0) frees and returns NULL");
    free(grown);

    void* pool[64] = {0};
    bool churned = true;
    for (int round = 0; round < 3000 && churned; ++round) {
        int i = (round * 7919) % 64;
        if (pool[i]) {
            free(pool[i]);
            pool[i] = NULL;
        } else {
            size_t n = (size_t)(round % 700) + 1;
            pool[i] = malloc(n);
            churned = pool[i] != NULL;
            if (churned) memset(pool[i], round, n);
        }
    }
    check(churned, "3000 rounds of malloc/free");
    for (int i = 0; i < 64; ++i) free(pool[i]);
}

static void parseCheck(const char* s, int base, long expected, int used, const char* what) {
    char* end = (char*)1;
    long v = strtol(s, &end, base);
    check(v == expected && end == s + used, what);
}

static void numberChecks(void) {
    parseCheck("42", 10, 42, 2, "strtol plain number");
    parseCheck("  \t\n-17xyz", 10, -17, 7, "strtol skips whitespace, takes the sign, stops at junk");
    parseCheck("+9", 10, 9, 2, "strtol explicit plus");
    parseCheck("12\n", 10, 12, 2, "strtol stops at the newline");
    parseCheck("ff", 16, 255, 2, "strtol hex lowercase");
    parseCheck("7FzZ", 16, 127, 2, "strtol hex uppercase, stops at a letter past f");
    parseCheck("1012", 2, 5, 3, "strtol base 2 stops at a digit too big for the base");
    parseCheck("789", 8, 7, 1, "strtol base 8 stops at 8");
    parseCheck("zz", 36, 1295, 2, "strtol base 36");
    parseCheck("9223372036854775807", 10, INT64_MAX, 19, "strtol LONG_MAX");
    parseCheck("-9223372036854775808", 10, INT64_MIN, 20, "strtol LONG_MIN");
    parseCheck("", 10, 0, 0, "strtol empty: end stays at the start");
    parseCheck("abc", 10, 0, 0, "strtol no digits: end stays at the start");
    parseCheck("  -", 10, 0, 0, "strtol a lone sign isn't a number");
    parseCheck(" +x", 10, 0, 0, "strtol sign then junk isn't a number");
    check(strtol("123", NULL, 10) == 123, "strtol with a NULL end");

    check(atoi("0") == 0 && atoi("-250") == -250 && atoi(" 31 apples") == 31, "atoi");
    check(atoi("") == 0 && atoi("x") == 0, "atoi with no number gives 0");

    int unseeded = rand();
    srand(1);
    check(rand() == unseeded, "unseeded rand matches srand(1)");
    srand(12345);
    int first[8];
    for (int i = 0; i < 8; ++i) first[i] = rand();
    srand(12345);
    bool same = true;
    for (int i = 0; i < 8; ++i) same &= rand() == first[i];
    check(same, "the same seed repeats the sequence");
    srand(54321);
    check(rand() != first[0] || rand() != first[1], "a different seed gives a different sequence");
    bool inRange = true, bothParities = false, highHalf = false;
    int odd = 0, distinct = 0, prev = -1;
    for (int i = 0; i < 1000; ++i) {
        int r = rand();
        inRange &= r >= 0 && r <= RAND_MAX;
        odd += r & 1;
        highHalf |= r > RAND_MAX / 2;
        distinct += r != prev;
        prev = r;
    }
    bothParities = odd > 400 && odd < 600;
    check(inRange, "rand stays in 0..RAND_MAX");
    check(bothParities && highHalf && distinct == 1000, "rand looks random (parity balanced, uses the high half)");
}

static void systemCallChecks(void) {
    check(getpid() > 0, "getpid");
    check(write(2, "x", 1) == PuntBadFileDescriptor, "write to fd 2 is rejected");
    check(write(1, (const void*)0xFFFF800000000000ull, 1) == PuntBadAddress, "write from a kernel address is rejected");
    char in[4];
    check(read(1, in, sizeof in) == PuntBadFileDescriptor, "read from fd 1 is rejected");
    check(read(0, (void*)0xFFFF800000000000ull, 4) == PuntBadAddress, "read into a kernel address is rejected");
    check(read(0, (void*)(0x800000000000ull - 2), 4) == PuntBadAddress, "read past the end of user space is rejected");
    check(read(0, in, 0) == 0, "read of 0 bytes returns at once");
    uint64_t before = uptime_ms();
    yield();
    sleep_ms(20);
    uint64_t after = uptime_ms();
    check(before > 0 && after >= before + 20 && after < before + 1000, "uptime_ms moves with sleep_ms");
}

static void sharedMemoryChecks(void) {
    void* p = NULL;
    int64_t id = share_create(3 * 4096 - 100, &p);
    check(id > 0 && p != NULL && ((uintptr_t)p & 0xFFF) == 0, "share_create gives an id and a page-aligned address");
    if (id <= 0 || !p) return;

    unsigned char* bytes = p;
    bool zeroed = true;
    for (int i = 0; i < 3 * 4096; ++i) zeroed &= bytes[i] == 0;
    check(zeroed, "a new region is zeroed");
    memset(bytes, 0x5A, 3 * 4096);
    bool kept = true;
    for (int i = 0; i < 3 * 4096; ++i) kept &= bytes[i] == 0x5A;
    check(kept, "all of a rounded-up region is writable");

    void* p2 = NULL;
    int64_t id2 = share_create(4096, &p2);
    check(id2 > 0 && id2 != id, "a second region gets a new id");
    check((unsigned char*)p2 == bytes + 4 * 4096, "the next region leaves an unmapped guard page");
    check(share_unmap(id2) == PuntNoError, "share_unmap");

    check(share_map(id) == PuntAlreadyMapped, "mapping a region twice is rejected");
    check(share_map(0) == PuntBadHandle && share_map(id + 1000) == PuntBadHandle, "share_map rejects unknown ids");
    check(share_unmap(id + 1000) == PuntBadHandle, "share_unmap rejects unknown ids");

    void* q = (void*)1;
    check(share_create(0, &q) < 0 && q == (void*)1, "share_create rejects size 0 and leaves the address alone");
    check(share_create(4096, (void**)0xFFFF800000000000ull) == PuntBadAddress, "share_create won't write the address into the kernel");

    check(share_unmap(id) == PuntNoError, "share_unmap of the first region");
    check(share_unmap(id) == PuntBadHandle, "unmapping twice is rejected");
    check(share_map(id) == PuntBadHandle, "a region freed with its last mapping can't be mapped again");

    void* left = NULL;
    check(share_create(2 * 4096, &left) > 0, "a region left mapped for exit to clean up");
}

int main(void) {
    printfChecks();
    stringChecks();
    heapChecks();
    numberChecks();
    systemCallChecks();
    sharedMemoryChecks();
    report.done = 1;
    if (report.failures) printf("libctest: %u of %u checks failed\n", (unsigned)report.failures, (unsigned)report.checks);
    else printf("libctest: all %u checks pass\n", (unsigned)report.checks);
    return report.failures ? 1 : 0;
}
