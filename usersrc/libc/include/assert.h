#pragma once
#include <stdio.h> // IWYU pragma: export
#include <stdlib.h> // IWYU pragma: export

#define assert(x) ((x) ? (void)0 : \
    (fprintf(stderr, "%s:%d: assert failed: %s\n", __FILE__, __LINE__, #x), exit(134)))
