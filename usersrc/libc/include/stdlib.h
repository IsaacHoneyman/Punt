#pragma once
#include <stddef.h>

__attribute__((noreturn)) void exit(int status);
void* malloc(size_t size); // a block atleast size, 16-byte aligned
void free(void* p);
void* calloc(size_t n, size_t size);
void* realloc(void* p, size_t size);

long strtol(const char* s, char** end, int base);
int atoi(const char* s);
double atof(const char* s);

#define RAND_MAX 2147483647
int rand(void);
void srand(unsigned seed);

int abs(int x); 

int system(const char* command);