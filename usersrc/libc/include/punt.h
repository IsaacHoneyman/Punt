#pragma once
#include <stdint.h>

void sleep_ms(uint64_t ms); 
uint64_t uptime_ms(void);

void yield(void);

int64_t share_create(uint64_t size, void** address);
int64_t share_map(uint64_t id);
int64_t share_unmap(uint64_t id);
int64_t share_grant(uint64_t id, uint64_t pid);