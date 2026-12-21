#include <punt.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "system_call_codes.h"

// One program, two roles. Run by the kernel test, it does the checks; its exit code is the number of checks
// if all passed, otherwise minus the first failed check. Spawned by itself (spawnServer), its first message is
// Serve and it becomes the server the checks talk to.

enum {
    Serve = 1, // become the server
    Ping,      // reply with each data word + 1
    Share,     // map region data[0], add 1 to its first u64, reply {share_map result, new value}
    Spawn,     // spawn another server, reply {its pid}
    Exit,      // exit with code (int64_t)data[0]
    Crash,     // page fault, so the kernel kills it with 128 + 14
    Quit,      // exit with the number of requests handled
    Reply,
};

static int checks, firstFailure;

static void check(bool ok, const char* what) {
    ++checks;
    if (ok) return;
    if (!firstFailure) firstFailure = checks;
    printf("ipctest: FAIL check %d: %s\n", checks, what);
}

static PuntMessage msg(uint64_t type, uint64_t d0) { return (PuntMessage){.type = type, .data = {d0}}; }

// Up to 1 s for a message of this type; other types are dropped
static bool expect(PuntMessage* out, uint64_t type) {
    uint64_t end = uptime_ms() + 1000;
    while (uptime_ms() < end)
        if (ipc_receive(out, 100) == PuntNoError && out->type == type) return true;
    return false;
}

static int64_t spawnServer(void) {
    int64_t pid = spawn("ipctest.elf");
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

static void spawnChecks(void) {
    char name[66];
    memset(name, 'a', 65);
    name[65] = '\0';
    check(spawn(name) == PuntBadAddress, "spawn with a 65 character name");
    name[64] = '\0';
    check(spawn(name) == PuntNoProgram, "spawn with a 64 character name is allowed (and not found)");
    check(spawn("") == PuntBadAddress, "spawn with an empty name");
    check(spawn("nope.elf") == PuntNoProgram, "spawn of a program not in the initrd");

    int64_t code;
    check(wait_pid((uint64_t)getpid(), &code) == PuntMissingPid, "wait on yourself");
    check(wait_pid(0, &code) == PuntMissingPid, "wait on a task that isn't your child");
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
    check(r.senderPid == (uint64_t)echo && r.data[0] == (uint64_t)echo && (int64_t)r.data[1] == 68,
          "ChildExited names the child and carries its exit code");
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

int main(void) {
    PuntMessage first;
    if (ipc_receive(&first, 100) == PuntNoError && first.type == Serve) return serve();
    mailboxChecks();
    pointerChecks();
    spawnChecks();
    echoChecks();
    endServer(Exit, -4, -4, "negative exit code (-4, same value as PuntMissingPid) arrives intact");
    endServer(Crash, 0, 128 + 14, "a crashing child is reported as 128 + the page fault vector");
    orphanChecks();
    return firstFailure ? -firstFailure : checks;
}
