#include <punt.h>
#include <stdint.h>
#include <string.h>
#include "system_call.h"
#include "system_call_codes.h"
#include "system_info.h"

void sleep_ms(uint64_t ms) { system_call1(PuntSleep, ms); }
uint64_t uptime_ms() { return system_call0(PuntUptime); } 

void yield() { system_call0(PuntYield); }
int64_t kill(uint64_t pid) { return system_call1(PuntKill, pid); }

int64_t share_create(uint64_t size, void **address) { return system_call2(PuntShareCreate, size, (uint64_t)address); }
int64_t share_map(uint64_t id) { return system_call1(PuntShareMap, id); }
int64_t share_unmap(uint64_t id) { return system_call1(PuntShareUnmap, id); }
int64_t share_grant(uint64_t id, uint64_t pid) { return system_call2(PuntShareGrant, id, pid); }

int64_t ipc_send(uint64_t pid, const struct PuntMessage *msg) { return system_call2(PuntSend, pid, (uint64_t)msg); }
int64_t ipc_receive(struct PuntMessage *msg, uint64_t ms) { return system_call2(PuntReceive, (uint64_t)msg, ms); }

int64_t spawn(const char *name) { return system_call2(PuntSpawn, (uint64_t)name, strlen(name)); }
int64_t wait_pid(uint64_t pid, int64_t *code) { return system_call2(PuntWait, pid, (uint64_t)code); }

int64_t claim_display(struct PuntDisplay *display) { return system_call1(PuntClaimDisplay, (uint64_t)display); }
uint64_t compositor_pid() { return system_call0(PuntDisplayOwner); }

int64_t memory_info(struct MemoryInfo *info) { return system_call1(PuntMemoryInfo, (uint64_t)info); }
int64_t file_info(struct FileInfo* info, uint64_t id) { return system_call2(PuntFileInfo, (uint64_t)info, id); }
int64_t process_info(struct ProcessInfo *info, uint64_t id) { return system_call2(PuntProcessInfo, (uint64_t)info, id); }