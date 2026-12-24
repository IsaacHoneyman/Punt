#include "inter_process.h"
#include "punt.h"
#include "system_call_codes.h"
#include <stdint.h>
#include <desktop.h>

#define grad(n) ((n) % 2 == 0 ? rgb(24 + x / 8, 20 + y / 16, 56 + (x + y) / 8) : rgb(20 + y / 16, 44 + (x + y) / 8, 56 + x / 8))

int main(void) {
    PuntMessage msg;
    int64_t result = ipc_receive(&msg, 1000);
    if (result < 0 || msg.type != Introduction) return PuntScaredAndAlone;
    uint64_t compPid = msg.data[0];

    ipc_send(compPid, &(PuntMessage){.type = CreateWindow, .data = {256, 256, 0x707061206F6D6564}});
    result = ipc_receive(&msg, 1000);
    if (result < 0 || msg.type != CreatedWindow) return PuntBadArguments;
    if ((int64_t)msg.data[0] < 0) return (int64_t)msg.data[0];

    int64_t address = share_map(msg.data[1]);
    if (address < 0) return address;
    uint32_t* pixels = (uint32_t*)address;

    for (uint32_t y = 0; y < 256; ++y) {
        for (uint32_t x = 0; x < 256; ++x) {
            pixels[y * 256 + x] = grad(0);
        }
    }

    ipc_send(compPid, &(PuntMessage){.type = PresentWindow, .data = {msg.data[0]}});

    uint64_t windowId = msg.data[0];
    uint64_t g = 1;
    for (;;) {
        result = ipc_receive(&msg, 1000);
        if (result == PuntTimeout) {
            result = ipc_send(compPid, &(PuntMessage){.type = PresentWindow, .data = {windowId}});
            if (result == PuntMissingPid) return PuntNoError;
            continue;
        }

        if (result < 0) continue;
        if (msg.type == TerminateWindow) return PuntNoError;
        if (msg.type == KeyEvent && msg.data[2]) {
            for (uint32_t y = 0; y < 256; ++y) {
                for (uint32_t x = 0; x < 256; ++x) {
                    pixels[y * 256 + x] = grad(g);
                }
            }
            ++g;
            ipc_send(compPid, &(PuntMessage){.type = PresentWindow, .data = {windowId}});
        }
        else if (msg.type == MouseEvent && (msg.data[2] & PUNT_MOUSE_LEFT)) {
            for (uint64_t y = msg.data[1]; y < msg.data[1] + 4 && y < 256; ++y)
                for (uint64_t x = msg.data[0]; x < msg.data[0] + 4 && x < 256; ++x)
                    pixels[y * 256 + x] = COLOUR_WHITE;
           ipc_send(compPid, &(PuntMessage){.type = PresentWindow, .data = {windowId}});
        }       
    }
}  