#include "punt.h"
#include "system_call_codes.h"
#include "util.h"
#include <desktop.h>
#include <inter_process.h>
#include <stdint.h>
#include <string.h>

static constexpr uint64_t STANDARD_TIMEOUT = 1000;
static uint64_t compositorPid;

static int64_t waitForMessage(DesktopMessage type, PuntMessage* msg, uint64_t timeout) {
    uint64_t wait = uptime_ms() + timeout;
    int64_t result;

    for (uint64_t now = uptime_ms(); now < wait; now = uptime_ms()) {
        if ((result = ipc_receive(msg, wait - now)) < 0) return result;

        if (msg->type != type) continue; // we dont care
        return PuntNoError;
    }

    return PuntTimeout;
}

static int64_t forceMessage(PuntMessage* msg) {
    int64_t result;
    while ((result = ipc_send(compositorPid, msg)) == PuntMailboxFull) sleep_ms(1);
    return result;
}

bool init_app() {
    compositorPid = compositor_pid(); // 0 -> kernel, i.e. no compositor
    return compositorPid;
}

int64_t create_window(AppWindow *window, uint64_t width, uint64_t height, const char *title) {
    PuntMessage msg = { .type = CreateWindow, .data = { width, height } };
    memcpy(&msg.data[2], title, min(strlen(title), 16));
    int64_t result = forceMessage(&msg);
    if (result < 0) return result;
    if ((result = waitForMessage(CreatedWindow, &msg, STANDARD_TIMEOUT)) < 0) return result;
    if ((int64_t)msg.data[0] < 0) return (int64_t)msg.data[0];
    if ((result = share_map(msg.data[1])) < 0) return result;

    *window = (AppWindow){.id = msg.data[0], .shareId = msg.data[1], 
        .canvas = {.width = width, .height = height, .top = 0, .left = 0, 
        .bottom = height, .right = width, .pixels = (uint32_t*)result}};

    return PuntNoError;
}

int64_t present_window(AppWindow *window) {
    return forceMessage(&(PuntMessage){ .type = PresentWindow, .data = {window->id} }); 
}

int64_t set_window_title(AppWindow *window, const char *title) {
    PuntMessage msg = { .type = SetWindowTitle, .data = { window->id } };
    memcpy(&msg.data[2], title, min(strlen(title), 16));
    return forceMessage(&msg);
}

void close_window(AppWindow *window) {
    share_unmap(window->shareId);
    forceMessage(&(PuntMessage){ .type = CloseWindow, .data = {window->id} });
}

int64_t allow_window_maximise(AppWindow *window, bool on) {
    return forceMessage(&(PuntMessage){ .type = AllowMaximise, .data = {window->id, on}});
}

int64_t capture_mouse(AppWindow *window, bool on) {
    return forceMessage(&(PuntMessage){ .type = CaptureMouse, .data = {window->id, on}});
}

int64_t wait_event(PuntMessage *msg, uint64_t ms) {
    int64_t result = ipc_receive(msg, ms);
    if (result == PuntTimeout && compositor_pid() != compositorPid)
        return PuntScaredAndAlone;
    return result;
}