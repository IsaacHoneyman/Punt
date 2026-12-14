#include <punt.h>
#include "system_call.h"
#include "system_call_codes.h"

void sleep_ms(uint64_t ms) { system_call1(PuntSleep, ms); }
uint64_t uptime_ms() { return system_call0(PuntUptime); } 

void yield() { system_call0(PuntYield); }