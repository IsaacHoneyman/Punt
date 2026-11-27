#include "drivers/keyboard.hpp"
#include "cpu/x86.hpp"
#include "drivers/keymap.hpp"
#include "lib/ring_buffer.hpp"
#include "lib/types.hpp"

namespace {

RingBuffer<byte, 128> keyEvents;

bool sawE0{false};
u8 skip{0};

bool down[256]{}; // keys currently down
bool caps{false};

bool feed(byte b, Keyboard::KeyEvent& out) {
    if (skip > 0) {
        --skip;
        return false;
    }

    if (b == 0xE1) { // pause
        skip = 5;
        return false;
    }

    if (b == 0xE0) {
        sawE0 = true;
        return false;
    }

    if (b == 0x00 || b == 0xFF || b == 0xFA || b == 0xFE) { // control
        sawE0 = false;
        return false;
    }

    out.pressed = !(b & 0x80);
    byte code = b & 0x7F;
    if (sawE0 && (code == 0x2A || code == 0x36)) {
        sawE0 = false;
        return false;
    }

    out.key = static_cast<Keyboard::Key>(sawE0 ? (0x80 | code) : code);
    sawE0 = false;
    return true;
}

} // namespace

void Keyboard::onEvent() {
    (void)keyEvents.push(inByte(0x60));
}

bool Keyboard::poll(Keyboard::KeyEvent& out) {
    byte b;
    while (keyEvents.pop(b))
        if (feed(b, out)) {
            if (out.key == Key::CapsLock && out.pressed == false)
                caps = !caps;
            down[static_cast<u8>(out.key)] = out.pressed;
            out.shift = shift();
            out.ctrl = ctrl();
            out.alt = alt();
            out.symbol = out.pressed ? toChar(out.key, out.shift, caps) : 0;
            return true;
        }
    return false;
}

bool Keyboard::pressed(Key key) { return down[static_cast<u8>(key)]; }
bool Keyboard::shift() { return pressed(Key::LeftShift) || pressed(Key::RightShift); }
bool Keyboard::ctrl() { return pressed(Key::LeftCtrl) || pressed(Key::RightCtrl); }
bool Keyboard::alt() { return pressed(Key::LeftAlt) || pressed(Key::RightAlt); }
bool Keyboard::capsLock() { return caps; }