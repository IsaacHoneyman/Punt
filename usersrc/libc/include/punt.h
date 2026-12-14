#pragma once
#include <stdint.h>

void sleep_ms(uint64_t ms); 
uint64_t uptime_ms(void);

void yield(void);