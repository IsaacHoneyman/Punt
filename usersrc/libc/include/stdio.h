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

#define SEEK_SET 0 
#define SEEK_CUR 1
#define SEEK_END 2

typedef struct FILE FILE;

FILE* fopen(const char* path, const char* mode);
size_t fread(void* out, size_t size, size_t count, FILE* file);
int fseek(FILE* file, long offset, int whence);
long ftell(FILE* file);
int fclose(FILE* file);