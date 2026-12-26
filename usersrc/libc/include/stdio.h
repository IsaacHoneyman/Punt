#pragma once
#include <stdarg.h>
#include <stddef.h>

#define EOF (-1)

int printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
int snprintf(char* buf, size_t size, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
int vsnprintf(char* buf, size_t size, const char* fmt, va_list args);
int vprintf(const char* fmt, va_list args);
int putchar(int c);
int puts(const char* s);

int getchar(void);

typedef struct FILE FILE;