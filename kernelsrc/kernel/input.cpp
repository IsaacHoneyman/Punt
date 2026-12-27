#include "input.hpp"
#include "bytes.h" // IWYU pragma: keep
#include "drivers/frame_buffer.hpp"
#include "drivers/keyboard.hpp"
#include "drivers/mouse.hpp"
#include "inter_process.h"
#include "interprocess/inter_process.hpp"
#include "lib/types.hpp"
#include "scheduler/scheduler.hpp"
#include "system_call_codes.h"

void Input::run() {
    memcpy(Scheduler::getCurrent()->name, "input", sizeof("input"));

    u64 lastOwner{0};
    Keyboard::Event k;
    Mouse::Event m;
    PuntMessage msg;
    bool pending{false};

    u64 dx, dy;
    u64 buttons;

    for (;;) {
        Scheduler::sleep(5); 

        u64 owner = FrameBuffer::get().getOwnerPid();
        if (owner != lastOwner) { // clear buffers
            while (Keyboard::poll(k)) {}
            while (Mouse::poll(m)) {}
            lastOwner = owner;
            buttons = 0;
            pending = false;
        }

        if (owner == 0) continue;
        
        if (pending) {
            if (InterProcess::send(owner, msg) == PuntMailboxFull) continue;
            pending = false;
        }

        while (!pending && Keyboard::poll(k)) {
            u64 mods = (k.shift ? PUNT_MOD_SHIFT : 0) | (k.ctrl ? PUNT_MOD_CTRL : 0) | (k.alt ? PUNT_MOD_ALT : 0);
            msg = {0, PuntKeyEvent, {static_cast<u64>(k.key), static_cast<u64>(k.symbol), k.pressed, mods}};
            pending = InterProcess::send(owner, msg) == PuntMailboxFull;
        }

        dx = dy = 0;
        while (!pending && Mouse::poll(m)) {
            u64 nButtons = (m.left ? PUNT_MOUSE_LEFT : 0) | (m.right ? PUNT_MOUSE_RIGHT : 0) | (m.middle ? PUNT_MOUSE_MIDDLE : 0);
            dx += m.dx;
            dy += m.dy;
            if (buttons != nButtons) {
                msg = {0, PuntMouseEvent, {static_cast<u64>(dx), static_cast<u64>(dy), nButtons}};
                buttons = nButtons;
                dx = dy = 0;
                pending = InterProcess::send(owner, msg) == PuntMailboxFull;
            }
        }

        if (!pending && (dx || dy)) {
            msg = {0, PuntMouseEvent, {static_cast<u64>(dx), static_cast<u64>(dy), buttons}};
            pending = InterProcess::send(owner, msg) == PuntMailboxFull;
        }
    }
}