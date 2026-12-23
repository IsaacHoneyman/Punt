#pragma once

// Value = scan code set 1 make code; E0-prefixed keys = 0x80 | code.
#define PUNT_KEYS(KEY) \
    KEY(None, 0x00) /* never produced by the decoder */                   \
    KEY(Escape, 0x01)                                                     \
    KEY(Digit1, 0x02)                                                     \
    KEY(Digit2, 0x03)                                                     \
    KEY(Digit3, 0x04)                                                     \
    KEY(Digit4, 0x05)                                                     \
    KEY(Digit5, 0x06)                                                     \
    KEY(Digit6, 0x07)                                                     \
    KEY(Digit7, 0x08)                                                     \
    KEY(Digit8, 0x09)                                                     \
    KEY(Digit9, 0x0A)                                                     \
    KEY(Digit0, 0x0B)                                                     \
    KEY(Minus, 0x0C)                                                      \
    KEY(Equal, 0x0D)                                                      \
    KEY(Backspace, 0x0E)                                                  \
    KEY(Tab, 0x0F)                                                        \
    KEY(Q, 0x10)                                                          \
    KEY(W, 0x11)                                                          \
    KEY(E, 0x12)                                                          \
    KEY(R, 0x13)                                                          \
    KEY(T, 0x14)                                                          \
    KEY(Y, 0x15)                                                          \
    KEY(U, 0x16)                                                          \
    KEY(I, 0x17)                                                          \
    KEY(O, 0x18)                                                          \
    KEY(P, 0x19)                                                          \
    KEY(BracketLeft, 0x1A)                                                \
    KEY(BracketRight, 0x1B)                                               \
    KEY(Enter, 0x1C)                                                      \
    KEY(LeftCtrl, 0x1D)                                                   \
    KEY(A, 0x1E)                                                          \
    KEY(S, 0x1F)                                                          \
    KEY(D, 0x20)                                                          \
    KEY(F, 0x21)                                                          \
    KEY(G, 0x22)                                                          \
    KEY(H, 0x23)                                                          \
    KEY(J, 0x24)                                                          \
    KEY(K, 0x25)                                                          \
    KEY(L, 0x26)                                                          \
    KEY(Semicolon, 0x27)                                                  \
    KEY(Quote, 0x28)                                                      \
    KEY(Backquote, 0x29)                                                  \
    KEY(LeftShift, 0x2A)                                                  \
    KEY(Backslash, 0x2B) /* UK: # ~ */                                    \
    KEY(Z, 0x2C)                                                          \
    KEY(X, 0x2D)                                                          \
    KEY(C, 0x2E)                                                          \
    KEY(V, 0x2F)                                                          \
    KEY(B, 0x30)                                                          \
    KEY(N, 0x31)                                                          \
    KEY(M, 0x32)                                                          \
    KEY(Comma, 0x33)                                                      \
    KEY(Period, 0x34)                                                     \
    KEY(Slash, 0x35)                                                      \
    KEY(RightShift, 0x36)                                                 \
    KEY(KeypadMultiply, 0x37)                                             \
    KEY(LeftAlt, 0x38)                                                    \
    KEY(Space, 0x39)                                                      \
    KEY(CapsLock, 0x3A)                                                   \
    KEY(F1, 0x3B)                                                         \
    KEY(F2, 0x3C)                                                         \
    KEY(F3, 0x3D)                                                         \
    KEY(F4, 0x3E)                                                         \
    KEY(F5, 0x3F)                                                         \
    KEY(F6, 0x40)                                                         \
    KEY(F7, 0x41)                                                         \
    KEY(F8, 0x42)                                                         \
    KEY(F9, 0x43)                                                         \
    KEY(F10, 0x44)                                                        \
    KEY(NumLock, 0x45)                                                    \
    KEY(ScrollLock, 0x46)                                                 \
    KEY(Keypad7, 0x47)                                                    \
    KEY(Keypad8, 0x48)                                                    \
    KEY(Keypad9, 0x49)                                                    \
    KEY(KeypadMinus, 0x4A)                                                \
    KEY(Keypad4, 0x4B)                                                    \
    KEY(Keypad5, 0x4C)                                                    \
    KEY(Keypad6, 0x4D)                                                    \
    KEY(KeypadPlus, 0x4E)                                                 \
    KEY(Keypad1, 0x4F)                                                    \
    KEY(Keypad2, 0x50)                                                    \
    KEY(Keypad3, 0x51)                                                    \
    KEY(Keypad0, 0x52)                                                    \
    KEY(KeypadPeriod, 0x53)                                               \
    KEY(IntlBackslash, 0x56) /* UK: \ | (extra key next to left Shift) */ \
    KEY(F11, 0x57)                                                        \
    KEY(F12, 0x58)                                                        \
    /* E0-prefixed: 0x80 | code */                                       \
    KEY(KeypadEnter, 0x9C) /* E0 1C */                                    \
    KEY(RightCtrl, 0x9D) /* E0 1D */                                      \
    KEY(KeypadDivide, 0xB5) /* E0 35 */                                   \
    KEY(PrintScreen, 0xB7) /* E0 37 */                                    \
    KEY(RightAlt, 0xB8) /* E0 38 (AltGr) */                               \
    KEY(Pause, 0xC5) /* E1 sequence; decoder emits it by hand */          \
    KEY(Home, 0xC7) /* E0 47 */                                           \
    KEY(Up, 0xC8) /* E0 48 */                                             \
    KEY(PageUp, 0xC9) /* E0 49 */                                         \
    KEY(Left, 0xCB) /* E0 4B */                                           \
    KEY(Right, 0xCD) /* E0 4D */                                          \
    KEY(End, 0xCF) /* E0 4F */                                            \
    KEY(Down, 0xD0) /* E0 50 */                                           \
    KEY(PageDown, 0xD1) /* E0 51 */                                       \
    KEY(Insert, 0xD2) /* E0 52 */                                         \
    KEY(Delete, 0xD3) /* E0 53 */                                         \
    KEY(LeftMeta, 0xDB) /* E0 5B (Windows/Super) */                       \
    KEY(RightMeta, 0xDC) /* E0 5C */                                      \
    KEY(ContextMenu, 0xDD) /* E0 5D */

typedef enum {
#define PUNT_KEY(name, code) Key##name = code,
    PUNT_KEYS(PUNT_KEY)
#undef PUNT_KEY
} PuntKey;
