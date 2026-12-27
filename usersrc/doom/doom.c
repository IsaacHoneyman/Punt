#include "doomgeneric.h"
#include "doomkeys.h"
#include "inter_process.h"
#include "punt.h"
#include "system_call_codes.h"
#include "d_event.h"
#include <desktop.h>
#include <keys.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static unsigned char toDoomKey(const PuntMessage* msg) {
    static unsigned char symbols[256];

    if (msg->data[2]) symbols[msg->data[0]] = msg->data[1]; // e.g. w = 'w' so doom keys work with ours
    switch (msg->data[0]) {
        case KeyW: case KeyUp: return KEY_UPARROW;
        case KeyS: case KeyDown: return KEY_DOWNARROW;
        case KeyA: case KeyComma: return KEY_STRAFE_L;
        case KeyD: case KeyPeriod: return KEY_STRAFE_R;
        case KeyLeft: return KEY_LEFTARROW;
        case KeyRight: return KEY_RIGHTARROW;
        case KeyLeftCtrl: case KeyRightCtrl: return KEY_FIRE;
        case KeySpace: return KEY_USE;
        case KeyLeftShift: case KeyRightShift: return KEY_RSHIFT;
        case KeyLeftAlt: case KeyRightAlt: return KEY_RALT;
        case KeyEscape: return KEY_ESCAPE;
        case KeyEnter: return KEY_ENTER;
        case KeyTab: return KEY_TAB;
        case KeyBackspace: return KEY_BACKSPACE;
        default: return symbols[msg->data[0]];
    }
}

static AppWindow window;

void DG_Init() {
    if (!init_app()) exit(1);
    if (create_window(&window, DOOMGENERIC_RESX, DOOMGENERIC_RESY, "Doom") < 0) exit(1);
    capture_mouse(&window, true);
}

void DG_DrawFrame() {
    memcpy(window.canvas.pixels, DG_ScreenBuffer, window.canvas.width * window.canvas.height * 4);
    present_window(&window);
}

uint32_t DG_GetTicksMs() { return uptime_ms(); }
void DG_SleepMs(uint32_t ms) { sleep_ms(ms); }
void DG_SetWindowTitle(const char *title) { set_window_title(&window, title); }

int DG_GetKey(int *pressed, unsigned char *key) {
    static int dx, buttons;
    static bool moved;

    PuntMessage msg;

    for (;;) {
        int64_t result = wait_event(&msg, 0);
        if (result == PuntScaredAndAlone) exit(0);
        if (result < 0) {
            if (moved) {
                event_t event = {.type = ev_mouse, .data1 = buttons, .data2 = dx};
                D_PostEvent(&event);
                dx = 0;
                moved = false;
            }
            return 0;
        }        
        if (msg.type == TerminateWindow) exit(0);

        if (msg.type == MouseMove) {
            dx += (int64_t)msg.data[0];
            buttons = msg.data[2] & 0xFF; // only held
            moved = true;
            continue;
        }
        
        if (msg.type != KeyEvent) continue;

        *pressed = msg.data[2];
        *key = toDoomKey(&msg);
        return 1;
    }

}

int main(void) {
    char* argv[] = {"doom.elf", "-iwad", "doom1.wad"};
    doomgeneric_Create(3, argv);
    for (;;) { doomgeneric_Tick(); }
}