#pragma once
#include <stddef.h>
#include "bytes.h" // IWYU pragma: export

size_t strlen(const char* s); // length, not counting the \0

int strcmp(const char* a, const char* b); // 0 if equal, negative if a comes first, positive if b does
int strncmp(const char* a, const char* b, size_t n); // strcmp on at most the first n characters
int strcasecmp(const char* a, const char* b); // strcmp ignoring case
int strncasecmp(const char* a, const char* b, size_t n); // strncmp ignoring case

char* strcpy(char* dst, const char* src); // copies src and its \0, returns dst
char* strncpy(char* dst, const char* src, size_t n); // fills exactly n bytes, padded with \0 (no \0 if src is n or longer)
char* strdup(const char* s); // malloced copy to free later, NULL if out of memory

char* strchr(const char* s, int c); // first c in s, or NULL
char* strrchr(const char* s, int c); // last c in s, or NULL
char* strstr(const char* s, const char* find); // first find in s, or NULL
