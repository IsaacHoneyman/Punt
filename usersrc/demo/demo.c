#include "inter_process.h"
#include "punt.h"
#include "system_call_codes.h"
#include <stdint.h>
#include <desktop.h>

int main(void) {
    PuntMessage msg;
    int64_t result = ipc_receive(&msg, 1000);
    if (result < 0 || msg.type != Introduction) return PuntScaredAndAlone;
    uint64_t compPid = msg.data[0];

    ipc_send(compPid, &(PuntMessage){.type = CreateWindow, .data = {256, 256}});
    result = ipc_receive(&msg, 1000);
    if (result < 0 || msg.type != WindowCreated) return PuntScaredAndAlone;
    if ((int64_t)msg.data[0] < 0) return (int64_t)msg.data[0];

    int64_t address = share_map(msg.data[1]);
    if (address < 0) return address;
    uint32_t* pixels = (uint32_t*)address;

    for (uint32_t y = 0; y < 256; ++y) {
        for (uint32_t x = 0; x < 256; ++x) {
            pixels[y * 256 + x] = rgb(24 + x / 8, 20 + y / 16, 56 + (x + y) / 8);
        }
    }

    ipc_send(compPid, &(PuntMessage){.type = PresentWindow, .data = {msg.data[0]}});

    sleep_ms(6000);

    return PuntNoError;
}