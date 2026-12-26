#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <punt.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "inter_process.h"
#include "system_call_codes.h"

// All ring-3 checks. Exit code is the number of checks if all pass, otherwise minus the first failed check.
// Spawned by itself with a Serve message first, it becomes the server the IPC checks talk to.

static int checks, firstFailure;

static void check(bool ok, const char* what) {
    ++checks;
    if (ok) return;
    if (!firstFailure) firstFailure = checks;
    printf("usertest: FAIL check %d: %s\n", checks, what);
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
    check(write(2, "", 0) == 0, "fd 2 is open for writing");
    check(write(3, "x", 1) == PuntBadFileDescriptor, "write to an fd that isn't open is rejected");
    check(write(1, (const void*)0xFFFF800000000000ull, 1) == PuntBadAddress, "write from a kernel address is rejected");
    char in[4];
    check(read(1, in, sizeof in) == PuntBadFileDescriptor && read(2, in, sizeof in) == PuntBadFileDescriptor,
          "read from fds 1 and 2 is rejected");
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

enum {
    Serve = 1, // become the server
    Ping,      // reply with each data word + 1
    Share,     // map region data[0], add 1 to its first u64, reply {share_map result, new value}
    Spawn,     // spawn another server, reply {its pid}
    Exit,      // exit with code (int64_t)data[0]
    Crash,     // page fault, so the kernel kills it with 128 + 14
    Quit,      // exit with the number of requests handled
    Sleep,     // sleep for data[0] ms
    Spin,      // loop forever without a system call
    Read,      // wait for a line of keyboard input
    WaitFor,   // wait_pid on data[0]
    Reply,
};

static PuntMessage msg(uint64_t type, uint64_t d0) { return (PuntMessage){.type = type, .data = {d0}}; }

// Up to 1 s for a message of this type; other types are dropped
static bool expect(PuntMessage* out, uint64_t type) {
    uint64_t end = uptime_ms() + 1000;
    while (uptime_ms() < end)
        if (ipc_receive(out, 100) == PuntNoError && out->type == type) return true;
    return false;
}

static int64_t spawnServer(void) {
    int64_t pid = spawn("usertest.elf");
    PuntMessage m = msg(Serve, 0);
    if (pid > 0 && ipc_send(pid, &m) != PuntNoError) return -1;
    return pid;
}

static int serve(void) {
    int handled = 0;
    PuntMessage m;
    for (;;) {
        if (ipc_receive(&m, 5000) != PuntNoError) return -100; // nothing for 5 s
        PuntMessage r = {.type = Reply, .data = {m.data[0] + 1, m.data[1] + 1, m.data[2] + 1, m.data[3] + 1}};
        switch (m.type) {
            case Ping: break;
            case Share: {
                int64_t address = share_map(m.data[0]);
                r.data[0] = (uint64_t)address;
                if (address > 0) {
                    r.data[1] = ++*(volatile uint64_t*)(uintptr_t)address;
                    share_unmap(m.data[0]);
                }
                break;
            }
            case Spawn: r.data[0] = (uint64_t)spawnServer(); break;
            case Exit: return (int)(int64_t)m.data[0];
            case Crash: *(volatile uint64_t*)(uintptr_t)16 = 1; break;
            case Quit: return handled;
            case Sleep: sleep_ms(m.data[0]); break;
            case Spin: for (volatile bool on = true; on;) {} break;
            case Read: read(0, buf, sizeof buf); break;
            case WaitFor: { int64_t code; wait_pid(m.data[0], &code); break; }
            default: continue; // e.g. ChildExited from its own children
        }
        ++handled;
        ipc_send(m.senderPid, &r);
    }
}

static void mailboxChecks(void) {
    PuntMessage m, sentinel;
    memset(&sentinel, 0xAB, sizeof sentinel);
    m = sentinel;
    check(ipc_receive(&m, 0) == PuntTimeout, "receive(0) on an empty mailbox times out");
    check(memcmp(&m, &sentinel, sizeof m) == 0, "receive(0) timing out leaves the buffer alone");
    uint64_t start = uptime_ms();
    check(ipc_receive(&m, 30) == PuntTimeout, "receive(30) on an empty mailbox times out");
    check(uptime_ms() - start >= 30, "receive(30) blocked for 30 ms");
    check(memcmp(&m, &sentinel, sizeof m) == 0, "receive(30) timing out leaves the buffer alone");

    uint64_t self = (uint64_t)getpid();
    PuntMessage out = {.senderPid = 999, .type = 7, .data = {1, 2, 3, UINT64_MAX}};
    check(ipc_send(self, &out) == PuntNoError, "send to self");
    check(ipc_receive(&m, 0) == PuntNoError, "receive own message");
    check(m.senderPid == self, "kernel overwrote the forged senderPid");
    check(m.type == 7 && m.data[0] == 1 && m.data[1] == 2 && m.data[2] == 3 && m.data[3] == UINT64_MAX,
          "type and data arrive intact");

    out.type = PUNT_IPC_CODES;
    check(ipc_send(self, &out) == PuntBadType, "kernel type PUNT_IPC_CODES rejected");
    out.type = UINT64_MAX;
    check(ipc_send(self, &out) == PuntBadType, "kernel type UINT64_MAX rejected");
    out.type = PUNT_IPC_CODES - 1;
    check(ipc_send(self, &out) == PuntNoError, "highest user type accepted");
    check(ipc_receive(&m, 0) == PuntNoError && m.type == PUNT_IPC_CODES - 1, "highest user type received");
    check(ipc_receive(&m, 0) == PuntTimeout, "rejected sends left nothing in the mailbox");
    check(ipc_send(0xFFFFFFFF, &out) == PuntMissingPid, "send to a pid that doesn't exist");

    bool allSent = true;
    for (uint64_t i = 0; i < 16; ++i) {
        out = msg(8, i);
        allSent &= ipc_send(self, &out) == PuntNoError;
    }
    check(allSent, "16 sends fill the mailbox");
    check(ipc_send(self, &out) == PuntMailboxFull, "17th send: mailbox full");
    bool inOrder = true;
    for (uint64_t i = 0; i < 16; ++i) inOrder &= ipc_receive(&m, 0) == PuntNoError && m.data[0] == i;
    check(inOrder, "16 messages come out in the order sent");
    check(ipc_receive(&m, 0) == PuntTimeout, "mailbox empty again");
}

static void pointerChecks(void) {
    uint64_t self = (uint64_t)getpid();
    PuntMessage m = msg(9, 0);
    check(ipc_send(self, NULL) == PuntBadAddress, "send from NULL");
    check(ipc_send(self, (const PuntMessage*)0xFFFFFFFF80000000) == PuntBadAddress, "send from a kernel address");
    check(ipc_send(self, &m) == PuntNoError, "queue one message");
    check(ipc_receive(NULL, 0) == PuntBadAddress, "receive into NULL");
    check(ipc_receive((PuntMessage*)(uintptr_t)&check, 0) == PuntBadAddress, "receive into read-only code");
    check(ipc_receive(&m, 0) == PuntNoError && m.type == 9, "the rejected receives didn't take the message");

    void* page;
    int64_t id = share_create(4096, &page); // a guard page always follows a region
    check(id > 0, "share_create for the page-end checks");
    if (id <= 0) return;
    PuntMessage* straddle = (PuntMessage*)((char*)page + 4096 - sizeof(PuntMessage) / 2);
    check(ipc_send(self, straddle) == PuntBadAddress, "send from a message running off its page");
    check(ipc_receive(straddle, 0) == PuntBadAddress, "receive into a message running off its page");
    PuntMessage* atEnd = (PuntMessage*)((char*)page + 4096 - sizeof(PuntMessage));
    *atEnd = msg(10, 0);
    check(ipc_send(self, atEnd) == PuntNoError, "send from a message ending exactly at the page end");
    check(ipc_receive(atEnd, 0) == PuntNoError && atEnd->type == 10, "receive into a message ending at the page end");
    share_unmap(id);
}

static int argumentChild(int argc, char** argv) {
    if (strcmp(argv[1], "count") == 0) return argc;
    if (strcmp(argv[1], "fd3") == 0) return lseek(3, 0, SEEK_CUR);
    if (strcmp(argv[1], "noerr") == 0)
        return close(2) == PuntNoError && fprintf(stderr, "x") == EOF && putc('x', stderr) == EOF &&
               fwrite("x", 1, 1, stderr) == 0 && fprintf(stdout, "%s", "") == 0 ? 78 : -1;
    if (strcmp(argv[1], "assert") == 0) {
        close(2);
        assert(argc == 2);
        assert(argc == 3);
        return 1;
    }
    if (strcmp(argv[1], "closed") == 0) return close(1) == PuntNoError ? write(1, "x", 1) : 1;
    bool ok = argc == 4 && strcmp(argv[0], "usertest.elf") == 0 && strcmp(argv[2], "red") == 0 &&
              strcmp(argv[3], "300") == 0 && argv[4] == NULL;
    return ok ? 77 : -1;
}

static int64_t exitCodeOf(const char* line) {
    int64_t pid = spawn(line), code;
    PuntMessage m;
    if (pid < 0) return pid;
    if (wait_pid(pid, &code) != PuntNoError) return -1;
    expect(&m, PuntChildExited);
    return code;
}

static void spawnChecks(void) {
    char line[257];
    memset(line, 'a', 256);
    line[256] = '\0';
    check(spawn(line) == PuntBadAddress, "spawn with a 256 character line");
    line[255] = '\0';
    check(spawn(line) == PuntNoProgram, "spawn with a 255 character name (not found)");

    check(exitCodeOf("usertest.elf split red 300") == 77, "arguments arrive split, ending in NULL");
    check(exitCodeOf("usertest.elf  split   red 300  ") == 77, "repeated and trailing spaces make no empty arguments");
    strcpy(line, "usertest.elf count");
    for (size_t i = strlen(line); i + 2 <= 255; i += 2) strcpy(line + i, " a");
    check(exitCodeOf(line) == 120, "a full length line of one letter arguments");

    check(spawn("") == PuntBadAddress, "spawn with an empty name");
    check(spawn("nope.elf") == PuntNoProgram, "spawn of a program not in the initrd");

    int64_t code;
    check(wait_pid((uint64_t)getpid(), &code) == PuntMissingPid, "wait on yourself");
    check(wait_pid(0, &code) == PuntMissingPid, "wait on a task that isn't your child");
}

static void fileChecks(void) {
    char longName[102], a[64], b[64];
    memset(longName, 'a', 101);
    longName[101] = '\0';
    check(open("nope.txt") == PuntNoFile, "open a file that doesn't exist");
    check(open("") == PuntBadAddress && open(longName) == PuntBadAddress, "open with an empty or 101 character name");
    longName[100] = '\0';
    check(open(longName) == PuntNoFile, "open with a 100 character name (not found)");

    int fd = open("usertest.elf");
    check(fd == 3, "the first file opened gets fd 3");
    if (fd != 3) return;
    check(read(fd, a, 4) == 4 && memcmp(a, "\x7F" "ELF", 4) == 0, "read starts at the beginning of the file");
    check(lseek(fd, 0, SEEK_CUR) == 4, "read moved the position on by the bytes copied");

    int64_t size = lseek(fd, 0, SEEK_END);
    check(size > 4096, "SEEK_END gives the file size");
    memset(a, 0x5A, sizeof a);
    check(read(fd, a, sizeof a) == 0 && a[0] == 0x5A, "read at the end gives 0 and leaves the buffer alone");
    check(lseek(fd, -5, SEEK_END) == size - 5, "SEEK_END with a negative offset");
    check(read(fd, a, sizeof a) == 5 && a[5] == 0x5A && a[63] == 0x5A, "a read past the end stops at the last byte");
    check(lseek(fd, 0, SEEK_CUR) == size, "a short read leaves the position at the end");

    check(lseek(fd, 100, SEEK_SET) == 100 && lseek(fd, 20, SEEK_CUR) == 120 && lseek(fd, -40, SEEK_CUR) == 80,
          "SEEK_SET and SEEK_CUR, forwards and backwards");
    check(lseek(fd, -1, SEEK_SET) == 0 && lseek(fd, INT64_MIN, SEEK_SET) == 0, "seeking before the start stops at 0");
    check(lseek(fd, 1, SEEK_END) == size && lseek(fd, INT64_MAX, SEEK_SET) == size, "seeking past the end stops at the end");
    check(lseek(fd, 0, 3) == PuntBadArguments && lseek(fd, 0, -1) == PuntBadArguments, "unknown whence is rejected");

    lseek(fd, 0, SEEK_SET);
    int64_t total = 0, n;
    while ((n = read(fd, buf, 100)) > 0) total += n;
    check(n == 0 && total == size, "reading in a loop covers the whole file");

    lseek(fd, 0, SEEK_SET);
    check(read(fd, (void*)0xFFFF800000000000ull, 4) == PuntBadAddress &&
          read(fd, (void*)(uintptr_t)&check, 4) == PuntBadAddress, "read a file into the kernel or read-only code");
    check(lseek(fd, 0, SEEK_CUR) == 0, "a rejected read doesn't move the position");
    check(write(fd, "x", 1) == PuntBadFileDescriptor, "write to a file is rejected");

    int second = open("usertest.elf");
    check(second == 4, "a second open of the same file gets the next fd");
    lseek(second, 64, SEEK_SET);
    check(lseek(fd, 0, SEEK_CUR) == 0, "each fd has its own position");
    lseek(fd, 64, SEEK_SET);
    check(read(fd, a, sizeof a) == 64 && read(second, b, sizeof b) == 64 && memcmp(a, b, sizeof a) == 0,
          "both fds read the same bytes");
    check(exitCodeOf("usertest.elf fd3") == PuntBadFileDescriptor, "a child can't use its parent's fds");
    check(exitCodeOf("usertest.elf closed") == PuntBadFileDescriptor, "write(1) fails after close(1)");

    check(close(fd) == PuntNoError && close(fd) == PuntBadFileDescriptor, "closing twice is rejected");
    check(read(fd, a, 4) == PuntBadFileDescriptor && lseek(fd, 0, SEEK_SET) == PuntBadFileDescriptor,
          "read and lseek fail on a closed fd");
    check(open("usertest.elf") == fd && lseek(fd, 0, SEEK_CUR) == 0, "open reuses the lowest free fd, back at position 0");

    bool filled = true;
    for (int i = 5; i < 16; ++i) filled &= open("usertest.elf") == i;
    check(filled, "13 files can be open at once");
    check(open("usertest.elf") == PuntTooMany, "the 14th is rejected");
    bool closed = true;
    for (int i = 3; i < 16; ++i) closed &= close(i) == PuntNoError;
    check(closed, "close them all");

    check(lseek(0, 0, SEEK_CUR) == PuntBadFileDescriptor && lseek(1, 0, SEEK_CUR) == PuntBadFileDescriptor,
          "the console can't be seeked");
    check(close(3) == PuntBadFileDescriptor && close(16) == PuntBadFileDescriptor && close(-1) == PuntBadFileDescriptor,
          "close of fds 3 (not open), 16 and -1");
    check(read(16, a, 4) == PuntBadFileDescriptor && read(-1, a, 4) == PuntBadFileDescriptor &&
          lseek(16, 0, SEEK_SET) == PuntBadFileDescriptor, "read and lseek reject fds outside the table");
}

static void stdioFileChecks(void) {
    check(fopen("nope.txt", "r") == NULL, "fopen of a file that doesn't exist");
    check(fopen("usertest.elf", "w") == NULL && fopen("usertest.elf", "") == NULL, "fopen for writing or with no mode");

    FILE* f = fopen("usertest.elf", "rb");
    check(f != NULL, "fopen for reading");
    if (!f) return;
    char a[64];
    check(ftell(f) == 0, "ftell starts at 0");
    check(fread(a, 1, 4, f) == 4 && memcmp(a, "\x7F" "ELF", 4) == 0 && ftell(f) == 4, "fread single bytes");
    check(fread(a, 4, 10, f) == 10 && ftell(f) == 44, "fread returns items, not bytes");
    check(fread(a, 0, 5, f) == 0 && fread(a, 5, 0, f) == 0 && ftell(f) == 44, "fread of nothing");

    check(fseek(f, 0, SEEK_END) == 0, "fseek returns 0, not the position");
    long size = ftell(f);
    check(size > 4096, "fseek to the end then ftell gives the size");
    check(fread(a, 1, 1, f) == 0, "fread at the end gives 0");
    check(fseek(f, -10, SEEK_END) == 0 && fread(a, 4, 5, f) == 2, "a partly read item at the end isn't counted");
    check(fseek(f, 0, 3) == -1, "fseek with an unknown whence");

    unsigned char* whole = malloc(size);
    check(whole != NULL, "malloc room for the whole file");
    if (whole) {
        fseek(f, 0, SEEK_SET);
        check(fread(whole, size, 1, f) == 1 && ftell(f) == size, "fread the whole file as one item");
        fseek(f, size / 2, SEEK_SET);
        check(fread(a, 1, sizeof a, f) == sizeof a && memcmp(a, whole + size / 2, sizeof a) == 0,
              "the middle of the file matches after fseek");
        free(whole);
    }
    check(fread((void*)0xFFFF800000000000ull, 1, 4, f) == 0, "fread into a kernel address gives 0");
    check(fclose(f) == 0, "fclose");

    bool reopened = true;
    for (int i = 0; i < 50; ++i) {
        f = fopen("usertest.elf", "r");
        reopened &= f != NULL && fclose(f) == 0;
    }
    check(reopened, "50 rounds of fopen and fclose don't run out of fds");
    f = fopen("usertest.elf", "r");
    check(f != NULL && close(3) == PuntNoError, "close the fd underneath a FILE");
    if (!f) return;
    check(fread(a, 1, 4, f) == 0 && ftell(f) == -1 && fseek(f, 0, SEEK_SET) == -1, "fread, ftell and fseek report a closed fd");
    check(fclose(f) == EOF, "fclose reports a closed fd");
}

static void newStringChecks(void) {
    char d[12], name[8] = {'E', '1', 'M', '1', 'S', 'K', 'Y', 'X'}, lower[8] = {'e', '1', 'm', '1', 's', 'k', 'y', 'x'};
    memset(d, '#', sizeof d);
    check(strncpy(d, "abc", 6) == d && memcmp(d, "abc\0\0\0######", 12) == 0, "strncpy pads with zeros up to n");
    memset(d, '#', sizeof d);
    strncpy(d, name, 8);
    check(memcmp(d, "E1M1SKYX####", 12) == 0, "strncpy of 8 unterminated characters adds no terminator");

    const char* path = "a/b/c";
    check(strrchr(path, '/') == path + 3, "strrchr finds the last match");
    check(strrchr(path, 'z') == NULL && strrchr(path, '\0') == path + 5, "strrchr misses, and finds the terminator");
    const char* text = "aaab doom doom";
    check(strstr(text, "doom") == text + 5, "strstr finds the first match");
    check(strstr(text, "aab") == text + 1, "strstr goes back after a partial match");
    check(strstr("doom", "om") != NULL && strstr("doom", "dm") == NULL && strstr("do", "doom") == NULL, "strstr at the end, and misses");
    check(strstr(text, "") == text, "strstr with nothing to find");

    char* copy = strdup("longer than eight characters");
    check(copy && strcmp(copy, "longer than eight characters") == 0, "strdup copies the whole string");
    free(copy);

    check(strcasecmp("DooM", "dOOm") == 0 && strcasecmp("", "") == 0, "strcasecmp ignores case");
    check(sign(strcasecmp("ABC", "abd")) == -1 && sign(strcasecmp("abd", "ABC")) == 1, "strcasecmp order");
    check(sign(strcasecmp("doom", "DOOMED")) == -1 && sign(strcasecmp("DOOMED", "doom")) == 1, "strcasecmp prefix sorts first");
    check(strcasecmp("[", "{") != 0 && strcasecmp("@", "`") != 0, "strcasecmp only folds letters");
    check(strncasecmp(name, lower, 8) == 0, "strncasecmp on unterminated arrays");
    check(strncasecmp("DOOMx", "doomy", 4) == 0 && strncasecmp("DOOMx", "doomy", 5) != 0, "strncasecmp stops at n");

    check(toupper('a') == 'A' && toupper('z') == 'Z' && toupper('A') == 'A', "toupper on letters");
    check(toupper('`') == '`' && toupper('{') == '{' && toupper('1') == '1' && toupper(0) == 0, "toupper leaves the rest alone");
    check(isspace(' ') && isspace('\t') && isspace('\n') && isspace('\r') && !isspace('a') && !isspace(0), "isspace");
}

static bool near(double a, double b) { return fabs(a - b) < 1e-9; }

static void newStdlibChecks(void) {
    check(abs(-5) == 5 && abs(5) == 5 && abs(0) == 0, "abs");
    check(fabs(-2.5) == 2.5 && fabs(2.5) == 2.5, "fabs");
    check(near(atof("2.75"), 2.75) && near(atof("  -0.5"), -0.5) && near(atof("+3"), 3), "atof with signs and spaces");
    check(near(atof(".5"), 0.5) && near(atof("5."), 5) && near(atof("123.456"), 123.456), "atof around the point");
    check(near(atof("2.5abc"), 2.5) && near(atof("1.2.3"), 1.2), "atof stops at the first bad character");
    check(atof("") == 0 && atof("abc") == 0 && atof("-") == 0, "atof with no number gives 0");
    check(system("ls") == -1 && remove("a") == -1 && rename("a", "b") == -1 && mkdir("a", 0755) == -1,
          "system, remove, rename and mkdir fail");
}

static void sscanfChecks(void) {
    int a = -9, b = -9;
    check(sscanf("640x400", "%dx%d", &a, &b) == 2 && a == 640 && b == 400, "sscanf reads two numbers");
    check(sscanf("0x1F", " 0x%x", &a) == 1 && a == 31, "sscanf hex");
    check(sscanf("017", " 0%o", &a) == 1 && a == 15, "sscanf octal");
    check(sscanf("  -42", " %i", &a) == 1 && a == -42, "sscanf skips spaces and reads a sign");
    a = b = -9;
    check(sscanf("5,", "%d,%d", &a, &b) == 1 && a == 5 && b == -9, "sscanf stops when the text runs out");
    a = -9;
    check(sscanf("abc", "%d", &a) == 0 && sscanf("12", "0x%x", &a) == 0 && a == -9, "sscanf mismatches store nothing");
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat"
#pragma clang diagnostic ignored "-Wformat-invalid-specifier"
    check(sscanf("5", "%q", &a) == 0 && sscanf("5", "%", &a) == 0 && a == -9, "sscanf stops at formats it doesn't know");
#pragma clang diagnostic pop
}

static void streamChecks(void) {
    check(fprintf(stdout, "usertest: %s", "stdout") == 16, "fprintf to stdout returns the length");
    check(putc(' ', stdout) == ' ' && putc('+', stderr) == '+', "putc returns the character");
    check(fwrite(" stderr\n", 4, 2, stderr) == 2, "fwrite returns items, not bytes");
    check(fflush(stdout) == 0, "fflush");
    FILE* f = fopen("usertest.elf", "r");
    check(f && fprintf(f, "x") == EOF && putc('x', f) == EOF && fwrite("x", 1, 1, f) == 0, "writing to a file fails");
    if (f) fclose(f);
    check(exitCodeOf("usertest.elf noerr") == 78, "stderr is fd 2, and closing it leaves stdout working");
    check(exitCodeOf("usertest.elf assert") == 134, "a failed assert exits with 134, a true one carries on");
}

static void echoChecks(void) {
    int64_t echo = spawnServer();
    check(echo > 0, "spawn a server");
    if (echo <= 0) return;
    PuntMessage m, r;

    bool pingsOk = true;
    for (uint64_t i = 0; i < 50; ++i) {
        m = (PuntMessage){.type = Ping, .data = {i, i * 2, i * 3, UINT64_MAX}};
        pingsOk &= ipc_send(echo, &m) == PuntNoError && ipc_receive(&r, 1000) == PuntNoError &&
                   r.senderPid == (uint64_t)echo && r.type == Reply && r.data[0] == i + 1 &&
                   r.data[1] == i * 2 + 1 && r.data[2] == i * 3 + 1 && r.data[3] == 0;
    }
    check(pingsOk, "50 round trips with the server");

    bool burstSent = true, burstBack = true;
    for (uint64_t i = 0; i < 16; ++i) {
        m = msg(Ping, i);
        burstSent &= ipc_send(echo, &m) == PuntNoError;
    }
    for (uint64_t i = 0; i < 16; ++i) burstBack &= ipc_receive(&r, 1000) == PuntNoError && r.data[0] == i + 1;
    check(burstSent, "16 sends without waiting fit in the server's mailbox");
    check(burstBack, "16 replies come back in order");

    void* page;
    int64_t id = share_create(4096, &page);
    volatile uint64_t* value = page;
    *value = 41;
    check(share_grant(id, echo) == PuntNoError, "grant a region to the server");
    m = msg(Share, id);
    check(ipc_send(echo, &m) == PuntNoError && ipc_receive(&r, 1000) == PuntNoError && (int64_t)r.data[0] > 0 &&
          r.data[1] == 42 && *value == 42, "the server maps the granted region and its write shows here");
    int64_t secret = share_create(4096, &page);
    m = msg(Share, secret);
    check(ipc_send(echo, &m) == PuntNoError && ipc_receive(&r, 1000) == PuntNoError &&
          (int64_t)r.data[0] == PuntBadHandle, "the server can't map a region it wasn't granted");
    share_unmap(id);
    share_unmap(secret);

    int64_t code = 0;
    check(wait_pid(echo, NULL) == PuntBadAddress, "wait_pid with a NULL code pointer");
    m = msg(Quit, 0);
    check(ipc_send(echo, &m) == PuntNoError, "tell the server to quit");
    check(expect(&r, PuntChildExited), "ChildExited arrives when the server quits");
    check(r.senderPid == 0 && r.data[0] == (uint64_t)echo && (int64_t)r.data[1] == 68,
          "ChildExited comes from the kernel (sender 0), names the child and carries its exit code");
    check(wait_pid(echo, &code) == PuntNoError && code == 68, "wait_pid collects the exit code");
    check(wait_pid(echo, &code) == PuntMissingPid, "a second wait on the same child fails");
}

// Spawns the server, sends it one request that ends it, then checks ChildExited and wait_pid both give want
static void endServer(uint64_t type, int64_t arg, int64_t want, const char* what) {
    int64_t echo = spawnServer(), code = 0;
    PuntMessage m = msg(type, (uint64_t)arg), r;
    check(echo > 0 && ipc_send(echo, &m) == PuntNoError && expect(&r, PuntChildExited) &&
          r.data[0] == (uint64_t)echo && (int64_t)r.data[1] == want &&
          wait_pid(echo, &code) == PuntNoError && code == want, what);
}

// a spawns b and c; b exits as a's zombie, then a quits: b must be freed with it, c must free itself
static void orphanChecks(void) {
    int64_t a = spawnServer(), b = -1, c = -1, code;
    PuntMessage m = msg(Spawn, 0), r;
    if (ipc_send(a, &m) == PuntNoError && ipc_receive(&r, 1000) == PuntNoError) b = (int64_t)r.data[0];
    if (ipc_send(a, &m) == PuntNoError && ipc_receive(&r, 1000) == PuntNoError) c = (int64_t)r.data[0];
    check(a > 0 && b > 0 && c > 0, "the server spawns two children of its own");
    if (a <= 0 || b <= 0 || c <= 0) return;

    m = msg(Exit, 5);
    check(ipc_send(b, &m) == PuntNoError, "tell grandchild b to exit");
    sleep_ms(50);
    check(wait_pid(b, &code) == PuntMissingPid, "can't wait on another task's child");
    check(ipc_send(b, &m) == PuntMissingPid, "b is a zombie: sends to it fail");

    m = msg(Quit, 0);
    check(ipc_send(a, &m) == PuntNoError && expect(&r, PuntChildExited) && r.data[0] == (uint64_t)a,
          "a quits with b a zombie and c alive");
    check(wait_pid(a, &code) == PuntNoError && code == 2, "a handled exactly the two spawns");
    check(ipc_send(c, &m) == PuntNoError, "c outlives its parent");
    check(ipc_receive(&r, 200) == PuntTimeout, "nobody here hears about orphan c exiting");
}

// Kills pid, then checks it ends promptly and both ChildExited and wait_pid say PuntKilled
static void killed(int64_t pid, const char* what) {
    PuntMessage r;
    int64_t code = 0;
    uint64_t start = uptime_ms();
    check(pid > 0 && kill(pid) == PuntNoError && expect(&r, PuntChildExited) && r.data[0] == (uint64_t)pid &&
          (int64_t)r.data[1] == PuntKilled && uptime_ms() - start < 500 &&
          wait_pid(pid, &code) == PuntNoError && code == PuntKilled, what);
}

static int64_t busyServer(uint64_t type, uint64_t arg) {
    int64_t pid = spawnServer();
    PuntMessage m = msg(type, arg);
    if (pid > 0) ipc_send(pid, &m);
    sleep_ms(30); // until it is really asleep, looping or blocked
    return pid;
}

static void killChecks(void) {
    PuntMessage m = msg(Spawn, 0), r;
    killed(spawnServer(), "kill a program before it has run");
    killed(busyServer(Ping, 0), "kill a program blocked in ipc_receive");
    killed(busyServer(Sleep, 60000), "kill a sleeping program");
    killed(busyServer(Spin, 0), "kill a program in an endless loop");
    killed(busyServer(Read, 0), "kill a program waiting for the keyboard");

    int64_t a = spawnServer(), b = -1, code;
    if (ipc_send(a, &m) == PuntNoError && ipc_receive(&r, 1000) == PuntNoError) b = (int64_t)r.data[0];
    check(a > 0 && b > 0, "a server with a child of its own");
    if (a <= 0 || b <= 0) return;
    check(kill(b) == PuntMissingPid, "can't kill another task's child");
    check(kill(getpid()) == PuntMissingPid, "can't kill yourself");
    check(kill(0) == PuntMissingPid && kill(1) == PuntMissingPid, "can't kill kernel tasks");
    check(kill(0xFFFFFFFF) == PuntMissingPid, "can't kill a pid that doesn't exist");

    m = msg(WaitFor, (uint64_t)b);
    ipc_send(a, &m);
    sleep_ms(30);
    killed(a, "kill a program blocked in wait_pid");
    m = msg(Ping, 1);
    check(ipc_send(b, &m) == PuntNoError && ipc_receive(&r, 1000) == PuntNoError && r.data[0] == 2,
          "its child is still running");
    m = msg(Quit, 0);
    ipc_send(b, &m);

    a = busyServer(Exit, 3);
    check(kill(a) == PuntMissingPid && wait_pid(a, &code) == PuntNoError && code == 3,
          "killing a zombie fails and keeps its exit code");
    expect(&r, PuntChildExited);
}

int main(int argc, char** argv) {
    if (argc > 1) return argumentChild(argc, argv);
    PuntMessage first;
    if (ipc_receive(&first, 100) == PuntNoError && first.type == Serve) return serve();
    printfChecks();
    stringChecks();
    heapChecks();
    numberChecks();
    systemCallChecks();
    sharedMemoryChecks();
    mailboxChecks();
    pointerChecks();
    spawnChecks();
    fileChecks();
    stdioFileChecks();
    newStringChecks();
    newStdlibChecks();
    sscanfChecks();
    streamChecks();
    echoChecks();
    endServer(Exit, -4, -4, "negative exit code (-4, same value as PuntMissingPid) arrives intact");
    endServer(Crash, 0, 128 + 14, "a crashing child is reported as 128 + the page fault vector");
    orphanChecks();
    killChecks();
    return firstFailure ? -firstFailure : checks;
}
