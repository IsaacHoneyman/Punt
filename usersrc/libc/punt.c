#include "punt.h"
#include "system_call.h"

void sleep_ms(uint64_t ms) { system_call1(PuntSleep, ms); }
void yield() { system_call0(PuntYield); }