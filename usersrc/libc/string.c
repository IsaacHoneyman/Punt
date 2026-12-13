#include <string.h>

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

char* strcpy(char* dst, const char* src) {
    memcpy(dst, src, strlen(src) + 1);
    return dst;
}

char* strchr(const char* s, int c) {
    for (; *s; ++s) {
        if (*s == (char)c) return (char*)s;
    }
    if ((char)c == '\0') return (char*)s;
    return NULL;
}