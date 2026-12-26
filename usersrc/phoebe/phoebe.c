#include "cursor.h"
#include "desktop.h"
#include "dock.h"
#include "inter_process.h"
#include "keys.h"
#include "rendering.h"
#include "system_call_codes.h"
#include "window.h"
#include <punt.h>
#include <stdint.h>

int main() {
    int64_t result = initRendering();
    if (result < 0)
        return result;

    initCursor();
    prepareRender();
    drawRender();

    bool running = true;
    uint64_t lastButtons = 0;
    int64_t dragging = -1;
    Point grab = {0, 0};
    for (;;) {
        uint64_t frame_end = uptime_ms() + 16;

        for (uint64_t now = uptime_ms(); now < frame_end; now = uptime_ms()) {
            PuntMessage msg;
            if (ipc_receive(&msg, frame_end - now) < 0)
                break;

            switch (msg.type) {
            case CreateWindow: {
                uint64_t shareId = 0;
                int64_t result = createWindow(msg, &shareId);
                PuntMessage reply = (PuntMessage){
                    .data = {result, shareId, 0, 0}, .type = CreatedWindow};
                ipc_send(msg.senderPid, &reply);
                break;
            }
            case PresentWindow: {
                presentWindow(msg.data[0], msg.senderPid);
                break;
            }
            case SetWindowTitle: {
                updateTitle(msg);
                break;
            }
            case CloseWindow: {
                closeWindow(msg.data[0], msg.senderPid);
                break;
            }
            case PuntChildExited: {
                closeWindowsOf(msg.data[0]);
                int64_t code;
                wait_pid(msg.data[0], &code);
                break;
            }
            case PuntKeyEvent: {
                if (msg.data[0] == KeyEscape && msg.data[2] && 
                msg.data[3] & PUNT_MOD_SHIFT && msg.data[3] & PUNT_MOD_CTRL) {
                    running = false;
                    break;
                }
                msg.type =
                    KeyEvent; // punt events can be sent by user processes
                Window* w = focusedWindow();
                if (w)
                    ipc_send(w->ownerPid, &msg);
                break;
            }
            case PuntMouseEvent: {
                moveCursor(msg.data[0], msg.data[1]);
                Point p = getCursorPosition();

                uint64_t buttons = msg.data[2];
                uint64_t pressed = buttons & ~lastButtons;
                lastButtons = buttons;
                if (pressed & PUNT_MOUSE_LEFT) {
                    const char* command = dockCommandAt(p);
                    if (command) { spawn(command); break; }
                    int64_t id = windowUnder(getCursorPosition());
                    if (id < 0)
                        break;
                    raiseWindow(id);

                    Window* w = windowAt(id);
                    if (overCloseButton(w, p)) {
                        if (w->closeAskedAt == 0) { // ask
                            int64_t sent = ipc_send(w->ownerPid,
                                     &(PuntMessage){.type = TerminateWindow,
                                                    .data = {w->id}});
                            if (sent == PuntMissingPid) closeWindowsOf(w->ownerPid);
                            else w->closeAskedAt = uptime_ms();
                        } else if (uptime_ms() - w->closeAskedAt > 1000) { // force it
                            kill(w->ownerPid);
                        }
                    } else if (p.y < w->y) {
                        dragging = id;
                        grab = (Point){p.x - w->x, p.y - w->y};
                    }
                }

                if (!(buttons & PUNT_MOUSE_LEFT))
                    dragging = -1;

                if (dragging >= 0) {
                    Window* w = windowAt(dragging);
                    if (!w) {
                        dragging = -1;
                        break;
                    }
                    moveWindow(w, p.x - grab.x, p.y - grab.y);
                }

                Window* w = focusedWindow();
                if (w && dragging < 0) {
                    int64_t x = p.x - w->x;
                    int64_t y = p.y - w->y;
                    if (x >= 0 && x < w->w && y >= 0 && y < w->h) {
                        PuntMessage event = {.type = MouseEvent,
                            .data = {x, y, (pressed << 8) | buttons, w->id}};
                        ipc_send(w->ownerPid, &event);
                    }
                }
                break;
            }
            }
        }

        if (!running)
            break;

        if (isDirty()) {
            prepareRender();
            drawRender();
        }

        Window* win;
        for (uint32_t i = 0; i < MAX_WINDOW_COUNT; ++i) {
            if (!(win = windowAt(i)) || !win->presented)
                continue;
            win->presented = false;
            PuntMessage reply =
                (PuntMessage){.data = {i}, .type = PresentedWindow};
            if (ipc_send(win->ownerPid, &reply) ==
                PuntMissingPid) { // process died
                closeWindowsOf(win->ownerPid);
            }
        }
    }

    for (uint64_t i = 0; i < MAX_WINDOW_COUNT; ++i) {
        Window* w = windowAt(i);
        if (w) kill(w->ownerPid);
    }

    return PuntNoError;
}