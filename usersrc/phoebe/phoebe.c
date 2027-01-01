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
    prepareRender(true);
    drawRender();

    bool running = true;
    uint64_t lastButtons = 0;
    int64_t dragging = -1, captured = -1;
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
                if (msg.data[0] == KeyEscape) {
                    captured = -1;
                    moveCursor(0, 0);
                    if (msg.data[2] && msg.data[3] & PUNT_MOD_SHIFT && msg.data[3] & PUNT_MOD_CTRL) {
                        running = false;
                        break;
                    }
                }
                msg.type = KeyEvent; // punt events can't be sent by user processes
                Window* w = focusedWindow();
                if (w)
                    ipc_send(w->ownerPid, &msg);
                break;
            }
            case PuntMouseEvent: {
                Window* capturer = windowAt(captured);
                if (!capturer || !capturer->wantsMouse) captured = -1;
                if (captured == -1) moveCursor(msg.data[0], msg.data[1]);

                Point p = getCursorPosition();

                uint64_t buttons = msg.data[2];
                uint64_t pressed = buttons & ~lastButtons;
                lastButtons = buttons;

                if (captured != -1) {
                    ipc_send(capturer->ownerPid, &(PuntMessage) {.type = MouseMove, 
                        .data = {msg.data[0], msg.data[1], (pressed << 8) | buttons, captured}});
                    break;
                }

                if (pressed & PUNT_MOUSE_LEFT) {
                    int64_t id = windowUnder(p);
                    if (id < 0) {
                        const char* command = dockCommandAt(p);
                        if (command) spawn(command);
                        break;
                    }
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
                    } else if (overMaximiseButton(w, p)) {
                        toggleMaximised(w);
                        break;
                        break;
                    } else if (p.y < w->y) {
                        if (!w->maximised) {
                            dragging = id;
                            grab = (Point){p.x - w->x, p.y - w->y};
                        }
                    } else if (w->wantsMouse) {
                        captured = id;
                        moveCursor(0, 0);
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
                    Rect area = imageArea(w);
                    int64_t x = p.x - area.x;
                    int64_t y = p.y - area.y;
                    if (x >= 0 && x < area.w && y >= 0 && y < area.h) {
                        PuntMessage event = {.type = MouseEvent,
                            .data = {x * w->w / area.w, y * w->h / area.h, (pressed << 8) | buttons, w->id}};
                        ipc_send(w->ownerPid, &event);
                    }
                }
                break;
            }
            case CaptureMouse: {
                Window* w = ownedWindowAt(msg.data[0], msg.senderPid);
                if (w) w->wantsMouse = msg.data[1];
                break;
            }
            case AllowMaximise: {
                Window* w = ownedWindowAt(msg.data[0], msg.senderPid);
                if (w && !w->maximised) {
                    w->canMaximise = msg.data[1];
                    markDirty(w->x, w->y - WINDOW_TITLE, w->viewW, WINDOW_TITLE);
                }
                break;
            }
            }
        }

        if (!running)
            break;

        if (isDirty()) {
            prepareRender(captured == -1);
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