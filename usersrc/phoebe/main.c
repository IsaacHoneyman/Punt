#include <stdint.h>

struct {
    uint64_t ownerPid;
    uint64_t shareId;
    uint32_t* pixels;
    int64_t w, h, x, y, used;
} windows[32];


int main(void) {

}