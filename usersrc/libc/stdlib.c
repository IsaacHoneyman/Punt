#include "stdlib.h"
#include "system_call.h"

__attribute__((noreturn)) void exit(int status) {
    system_call1(PuntExit, status);
    __builtin_unreachable();
}