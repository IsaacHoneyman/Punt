#pragma once
#include "lib/types.hpp"

namespace Keyboard {

// Value = scan code set 1 make code; E0-prefixed keys = 0x80 | code.
enum class Key : u8 {
    None = 0x00, // never produced by the decoder

    Escape = 0x01,
    Digit1 = 0x02,
    Digit2 = 0x03,
    Digit3 = 0x04,
    Digit4 = 0x05,
    Digit5 = 0x06,
    Digit6 = 0x07,
    Digit7 = 0x08,
    Digit8 = 0x09,
    Digit9 = 0x0A,
    Digit0 = 0x0B,
    Minus = 0x0C,
    Equal = 0x0D,
    Backspace = 0x0E,
    Tab = 0x0F,

    Q = 0x10,
    W = 0x11,
    E = 0x12,
    R = 0x13,
    T = 0x14,
    Y = 0x15,
    U = 0x16,
    I = 0x17,
    O = 0x18,
    P = 0x19,
    BracketLeft = 0x1A,
    BracketRight = 0x1B,
    Enter = 0x1C,
    LeftCtrl = 0x1D,

    A = 0x1E,
    S = 0x1F,
    D = 0x20,
    F = 0x21,
    G = 0x22,
    H = 0x23,
    J = 0x24,
    K = 0x25,
    L = 0x26,
    Semicolon = 0x27,
    Quote = 0x28,
    Backquote = 0x29,
    LeftShift = 0x2A,
    Backslash = 0x2B, // UK: # ~

    Z = 0x2C,
    X = 0x2D,
    C = 0x2E,
    V = 0x2F,
    B = 0x30,
    N = 0x31,
    M = 0x32,
    Comma = 0x33,
    Period = 0x34,
    Slash = 0x35,
    RightShift = 0x36,

    KeypadMultiply = 0x37,
    LeftAlt = 0x38,
    Space = 0x39,
    CapsLock = 0x3A,

    F1 = 0x3B,
    F2 = 0x3C,
    F3 = 0x3D,
    F4 = 0x3E,
    F5 = 0x3F,
    F6 = 0x40,
    F7 = 0x41,
    F8 = 0x42,
    F9 = 0x43,
    F10 = 0x44,
    NumLock = 0x45,
    ScrollLock = 0x46,

    Keypad7 = 0x47,
    Keypad8 = 0x48,
    Keypad9 = 0x49,
    KeypadMinus = 0x4A,
    Keypad4 = 0x4B,
    Keypad5 = 0x4C,
    Keypad6 = 0x4D,
    KeypadPlus = 0x4E,
    Keypad1 = 0x4F,
    Keypad2 = 0x50,
    Keypad3 = 0x51,
    Keypad0 = 0x52,
    KeypadPeriod = 0x53,

    IntlBackslash = 0x56, // UK: \ | (extra key next to left Shift)
    F11 = 0x57,
    F12 = 0x58,

    // E0-prefixed: 0x80 | code
    KeypadEnter = 0x9C,  // E0 1C
    RightCtrl = 0x9D,    // E0 1D
    KeypadDivide = 0xB5, // E0 35
    PrintScreen = 0xB7,  // E0 37
    RightAlt = 0xB8,     // E0 38 (AltGr)
    Pause = 0xC5,        // E1 sequence; decoder emits it by hand (see below)
    Home = 0xC7,         // E0 47
    Up = 0xC8,           // E0 48
    PageUp = 0xC9,       // E0 49
    Left = 0xCB,         // E0 4B
    Right = 0xCD,        // E0 4D
    End = 0xCF,          // E0 4F
    Down = 0xD0,         // E0 50
    PageDown = 0xD1,     // E0 51
    Insert = 0xD2,       // E0 52
    Delete = 0xD3,       // E0 53
    LeftMeta = 0xDB,     // E0 5B (Windows/Super)
    RightMeta = 0xDC,    // E0 5C
    ContextMenu = 0xDD,  // E0 5D
};

struct KeyEvent { Key key; char symbol; bool pressed; bool shift, ctrl, alt; };

void onEvent();
[[nodiscard]] bool poll(KeyEvent& out);

bool pressed(Key key);
bool shift();
bool ctrl();
bool alt();
bool capsLock();

} // namespace Keyboard