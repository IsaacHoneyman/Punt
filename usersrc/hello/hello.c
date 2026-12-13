#include "unistd.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <punt.h>

int main(void) {
    printf("testing stdlib...\n");
    char* buf = malloc(512); 
    if (!buf) return 1;
    buf[0] = 'A';
    buf = realloc(buf, 2048);
    if (buf[0] != 'A') return 1;
    uint32_t* cbuf = calloc(5, 4);
    for (int i = 0; i < 5; ++i) if (cbuf[i] != 0) return 1;
    free(buf);
    free(cbuf);
    char tbuf[6];
    snprintf(tbuf, 6, "hello");
    if (strcmp("hello", tbuf)) return 1;

    printf("stdlib, all tests passed\n");

    printf("Hello from userland, all in C!\n");
    printf("pid %d, %s\n", getpid(), "printf works");
    printf("sleeping for a second\n");
    sleep_ms(1000);
    printf("bye fr now\n");

    return 0;
}