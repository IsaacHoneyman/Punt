#include <stddef.h>

int main(int argc, char** argv);

int start_main(char* line) {
    static char* argv[129];
    int argc = 0;

    while (*line) {
        if (*line == ' ') { ++line; continue; }
        argv[argc++] = line;
        while (*line && *line != ' ') ++line;
        if (*line) *line++ = '\0';
    }

    argv[argc] = NULL;
    return main(argc, argv);
}
