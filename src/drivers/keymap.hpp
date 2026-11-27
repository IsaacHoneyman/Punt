#pragma once

#include "drivers/keyboard.hpp"
#include "lib/types.hpp"

// UK layout: Key -> ASCII character, without and with Shift.
// 0 means the key types nothing (modifiers, F-keys, arrows, or non-ASCII like £ and ¬).
struct KeyMap { char normal[256]; char shifted[256]; };

consteval KeyMap makeKeyMap() {
    using Keyboard::Key;
    KeyMap m{};
    auto set = [&m](Key k, char normal, char shifted) {
        m.normal[static_cast<u8>(k)] = normal;
        m.shifted[static_cast<u8>(k)] = shifted;
    };

    // Letters (Caps Lock applies to these only)
    set(Key::A, 'a', 'A'); set(Key::B, 'b', 'B'); set(Key::C, 'c', 'C');
    set(Key::D, 'd', 'D'); set(Key::E, 'e', 'E'); set(Key::F, 'f', 'F');
    set(Key::G, 'g', 'G'); set(Key::H, 'h', 'H'); set(Key::I, 'i', 'I');
    set(Key::J, 'j', 'J'); set(Key::K, 'k', 'K'); set(Key::L, 'l', 'L');
    set(Key::M, 'm', 'M'); set(Key::N, 'n', 'N'); set(Key::O, 'o', 'O');
    set(Key::P, 'p', 'P'); set(Key::Q, 'q', 'Q'); set(Key::R, 'r', 'R');
    set(Key::S, 's', 'S'); set(Key::T, 't', 'T'); set(Key::U, 'u', 'U');
    set(Key::V, 'v', 'V'); set(Key::W, 'w', 'W'); set(Key::X, 'x', 'X');
    set(Key::Y, 'y', 'Y'); set(Key::Z, 'z', 'Z');

    // Number row 
    set(Key::Digit1, '1', '!'); set(Key::Digit2, '2', '"');
    set(Key::Digit3, '3', 0);   set(Key::Digit4, '4', '$');
    set(Key::Digit5, '5', '%'); set(Key::Digit6, '6', '^');
    set(Key::Digit7, '7', '&'); set(Key::Digit8, '8', '*');
    set(Key::Digit9, '9', '('); set(Key::Digit0, '0', ')');
    set(Key::Minus, '-', '_');  set(Key::Equal, '=', '+');

    // Punctuation
    set(Key::BracketLeft, '[', '{'); set(Key::BracketRight, ']', '}');
    set(Key::Semicolon, ';', ':');   set(Key::Quote, '\'', '@');
    set(Key::Backquote, '`', 0);     // Shift gives ¬, not ASCII
    set(Key::Backslash, '#', '~');   // UK key left of Enter
    set(Key::IntlBackslash, '\\', '|'); // UK key right of left Shift
    set(Key::Comma, ',', '<'); set(Key::Period, '.', '>'); set(Key::Slash, '/', '?');

    // Whitespace and control
    set(Key::Space, ' ', ' ');
    set(Key::Enter, '\n', '\n');
    set(Key::Tab, '\t', '\t');
    set(Key::Backspace, '\b', '\b');
    set(Key::Escape, 0x1B, 0x1B);

    // Keypad (Num Lock ignored: always digits)
    set(Key::Keypad0, '0', '0'); set(Key::Keypad1, '1', '1');
    set(Key::Keypad2, '2', '2'); set(Key::Keypad3, '3', '3');
    set(Key::Keypad4, '4', '4'); set(Key::Keypad5, '5', '5');
    set(Key::Keypad6, '6', '6'); set(Key::Keypad7, '7', '7');
    set(Key::Keypad8, '8', '8'); set(Key::Keypad9, '9', '9');
    set(Key::KeypadPeriod, '.', '.');   set(Key::KeypadPlus, '+', '+');
    set(Key::KeypadMinus, '-', '-');    set(Key::KeypadMultiply, '*', '*');
    set(Key::KeypadDivide, '/', '/');   set(Key::KeypadEnter, '\n', '\n');

    return m;
}

inline constexpr KeyMap keymap = makeKeyMap();

// Character for a key press, or 0 if it types nothing.
// Caps Lock flips Shift for letters only, so Caps + Shift + a gives 'a'.
constexpr char toChar(Keyboard::Key k, bool shift, bool caps) {
    u8 i = static_cast<u8>(k);
    char lower = keymap.normal[i];
    bool letter = lower >= 'a' && lower <= 'z';
    bool useShifted = letter ? (shift != caps) : shift;
    return useShifted ? keymap.shifted[i] : lower;
}
