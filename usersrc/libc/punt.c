#include <punt.h>
#include "system_call.h"
#include "system_call_codes.h"

void sleep_ms(uint64_t ms) { system_call1(PuntSleep, ms); }
uint64_t uptime_ms() { return system_call0(PuntUptime); } 

void yield() { system_call0(PuntYield); }

int64_t share_create(uint64_t size, void **address) { return system_call2(PuntShareCreate, size, (uint64_t)address); }
int64_t share_map(uint64_t id) { return system_call1(PuntShareMap, id); }
int64_t share_unmap(uint64_t id) { return system_call1(PuntShareUnmap, id); }
int64_t share_grant(uint64_t id, uint64_t pid) { return system_call2(PuntShareGrant, id, pid); }