#pragma once
#include <stdarg.h>
#include <stddef.h>

#define EOF (-1)
typedef struct FILE FILE;

int printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
int snprintf(char* buf, size_t size, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
int vsnprintf(char* buf, size_t size, const char* fmt, va_list args);
int vprintf(const char* fmt, va_list args);
int vfprintf(FILE* file, const char* fmt, va_list args);
int fprintf(FILE* file, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
int putchar(int c);
int putc(int c, FILE* file);
int puts(const char* s);
int sscanf(const char* s, const char* fmt, ...);

int getchar(void);

#define SEEK_SET 0 
#define SEEK_CUR 1
#define SEEK_END 2

extern FILE* stdout, *stderr;

FILE* fopen(const char* path, const char* mode);
size_t fread(void* out, size_t size, size_t count, FILE* file);
size_t fwrite(const void* data, size_t size, size_t count, FILE* file);
int fseek(FILE* file, long offset, int whence);
int fflush(FILE* file);
long ftell(FILE* file);
int fclose(FILE* file);
int remove(const char* path);
int rename(const char* from, const char* to);