#include "desktop.h"
#include "inter_process.h"
#include "rendering.h"
#include "system_call_codes.h"
#include "unistd.h"
#include "window.h"
#include <punt.h>
#include <stdint.h>

int main(void) {
    int64_t result = initRendering();
    if (result < 0)
        return result;

    int64_t pid = spawn("demo.elf");
    ipc_send(pid, &(PuntMessage){.type = Introduction, .data = {getpid()}});

    // loop
    uint64_t start = uptime_ms();
    for (;;) {
        uint64_t frame_end = uptime_ms() + 16;
        bool draw = false;
        if (frame_end - start > 10'000)
            break;

        for (uint64_t now = uptime_ms(); now < frame_end; now = uptime_ms()) {
            PuntMessage msg;
            if (ipc_receive(&msg, frame_end - now) < 0)
                break;

            switch (msg.type) {
            case CreateWindow: {
                uint64_t shareId = 0;
                int64_t result = createWindow(msg, &shareId);
                PuntMessage reply = (PuntMessage){
                    .data = {result, shareId, 0, 0}, .type = WindowCreated};
                ipc_send(msg.senderPid, &reply);
                if (result >= 0)
                    draw = true;
                break;
            }
            case PresentWindow: {
                if (presentWindow(msg.data[0], msg.senderPid))
                    draw = true;
                break;
            }
            case CloseWindow: {
                if (closeWindow(msg.data[0], msg.senderPid))
                    draw = true;
                break;
            }
            case PuntChildExited: {
                closeWindowsOf(msg.data[0]);
                int64_t code;
                wait_pid(msg.data[0], &code);
                draw = true;
                break;
            }
            }
        }

        if (draw) {
            prepareRender();
            drawRender();
            Window* win;
            for (uint32_t i = 0; i < MAX_WINDOW_COUNT; ++i) {
                if (!(win = windowAt(i)) || !win->presented)
                    continue;
                win->presented = false;
                PuntMessage reply =
                    (PuntMessage){.data = {i}, .type = Presented};
                if (ipc_send(win->ownerPid, &reply) ==
                    PuntMissingPid) { // process died
                    closeWindowsOf(win->ownerPid);
                }
            }
        }
    }

    return PuntNoError;
}