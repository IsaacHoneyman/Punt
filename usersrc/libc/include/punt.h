#pragma once
#include <stdint.h>

struct PuntMessage;
struct PuntDisplay;
struct MemoryInfo;
struct FileInfo;
struct ProcessInfo;

void sleep_ms(uint64_t ms); 
uint64_t uptime_ms(void);

void yield(void);
int64_t kill(uint64_t pid);

int64_t share_create(uint64_t size, void** address);
int64_t share_map(uint64_t id);
int64_t share_unmap(uint64_t id);
int64_t share_grant(uint64_t id, uint64_t pid);

int64_t ipc_send(uint64_t pid, const struct PuntMessage* msg);
int64_t ipc_receive(struct PuntMessage* msg, uint64_t ms);

int64_t spawn(const char* name);
int64_t wait_pid(uint64_t pid, int64_t* code); // 0 or a PuntError, exit code in *code

int64_t claim_display(struct PuntDisplay* display);
uint64_t compositor_pid(); 

int64_t memory_info(struct MemoryInfo* info);
int64_t file_info(struct FileInfo* info, uint64_t id);
int64_t process_info(struct ProcessInfo* info, uint64_t id);
