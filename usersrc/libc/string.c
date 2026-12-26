#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int lower(int c) {
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

size_t strlen(const char *s) {
    size_t len = 0;
    for (; *s; ++s) ++len;
    return len;
}

int strcmp(const char *a, const char *b) {
    return memcmp(a, b, strlen(a) + 1); // regardless of a or b length same result
}

int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if ((unsigned char)a[i] < (unsigned char)b[i]) return -1;
        if ((unsigned char)a[i] > (unsigned char)b[i]) return 1; 
        if (a[i] == '\0') return 0;
    }
    return 0;
}

int strcasecmp(const char* a, const char* b) {
    size_t len = strlen(a) + 1;
    for (size_t i = 0; i < len; ++i) {
        if ((unsigned char)lower(a[i]) < (unsigned char)lower(b[i])) return -1;
        if ((unsigned char)lower(a[i]) > (unsigned char)lower(b[i])) return 1;
    }
    return 0;
}

int strncasecmp(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if ((unsigned char)lower(a[i]) < (unsigned char)lower(b[i])) return -1;
        if ((unsigned char)lower(a[i]) > (unsigned char)lower(b[i])) return 1; 
        if (a[i] == '\0') return 0;
    }
    return 0;
}

char* strcpy(char* dst, const char* src) {
    memcpy(dst, src, strlen(src) + 1);
    return dst;
}

char* strncpy(char* dst, const char* src, size_t n) {
    size_t toCopy = 0;
    while (toCopy < n && src[toCopy]) ++toCopy;
    memcpy(dst, src, toCopy);
    memset(dst + toCopy, '\0', n - toCopy);
    return dst;
}

char* strdup(const char* s) {
    size_t len = strlen(s) + 1;
    char* str = malloc(len);
    if (str) memcpy(str, s, len);
    return str;
}

char* strchr(const char* s, int c) {
    for (; *s; ++s) {
        if (*s == (char)c) return (char*)s;
    }
    if ((char)c == '\0') return (char*)s;
    return NULL;
}

char* strrchr(const char* s, int c) {
    const char* last = NULL;
    for (;; ++s) {
        if (*s == (char)c) last = s;
        if (*s == '\0') return (char*)last;
    }
}

char* strstr(const char* s, const char* find) {
    size_t len = strlen(find);
    for (;; ++s) {
        if (strncmp(s, find, len) == 0) return (char*)s;
        if (*s == '\0') return NULL;
    }
}
