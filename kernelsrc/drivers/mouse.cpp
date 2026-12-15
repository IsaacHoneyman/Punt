#include "drivers/mouse.hpp"
#include "cpu/x86.hpp"
#include "drivers/serial.hpp"
#include "lib/ring_buffer.hpp"

namespace {

constexpr u16 STATUS_COMMAND = 0x64;
constexpr u16 DATA = 0x60;  

bool waitWrite() {
    for (usize i = 0; i < 100'000; ++i) { // busy try (about 0.1-0.5s)
        if (!((inByte(STATUS_COMMAND) >> 1) & 1)) return true; // clear to write
        pause();  
    }
    return false; // no mouse
}

bool waitRead() {
    for (usize i = 0; i < 100'000; ++i) { // busy try (about 0.1-0.5s)
        if (inByte(STATUS_COMMAND) & 1) return true; // data ready
        pause();
    }
    return false;
}

bool commandWrite(byte val) {
    if (!waitWrite()) return false;
    outByte(STATUS_COMMAND, val);
    return true;
}

bool mouseWrite(byte val) {
    if (!commandWrite(0xD4)) return false; // write next byte to mouse instead of kb
    if (!waitWrite()) return false;
    outByte(DATA, val);
    if (!waitRead()) return false;
    return inByte(DATA) == 0xFA; // ack
}

RingBuffer<byte, 128> mouseEvents;

bool feed(byte b, Mouse::Event& out) {
    static byte buf[3], index{0};

    if (index == 0 && !(b >> 3 & 1)) return false; // landed mid packet
    buf[index++] = b;
    if (index != 3) return false;

    out.left = buf[0] & 1;
    out.right = (buf[0] >> 1) & 1;
    out.middle = (buf[0] >> 2) & 1;
    out.dx = buf[1] - (((buf[0] >> 4) & 1) ? 256 : 0);
    out.dy = -(buf[2] - (((buf[0] >> 5) & 1) ? 256 : 0));

    if ((buf[0] >> 6) & 1) out.dx = 0;
    if ((buf[0] >> 7) & 1) out.dy = 0;

    index = 0;
    return true;
}

} // namespace

#define onFail(action, msg) do { if (!(action)) { \
    Serial::writeF("Mouse: ", msg, "\n"); \
    commandWrite(0xAE); \
    return;  \
    } } \
    while (false)

void Mouse::init() {
    commandWrite(0xAD); // block keyboard input while getting mouse setup

    bool cleared{false};
    for (usize i = 0; i < 128; ++i) { // throw away leftover bytes
        if (!(inByte(STATUS_COMMAND) & 1)) { cleared = true; break; };
        inByte(DATA); // throw away
    }
    onFail(cleared, "broken controller");

    onFail(commandWrite(0xA8), "failed to enable port");
    onFail(commandWrite(0x20), "failed to place config byte");
    onFail(waitRead(), "wait read failed");
    byte config{inByte(DATA)};
    config |= (1 << 1); // controller will raise IRQ12 on send
    config &= ~(1 << 5); // lets mouse send stuff
    onFail(commandWrite(0x60), "failed to write mouse config");
    onFail(waitWrite(), "wait write failed");
    outByte(DATA, config);
    onFail(mouseWrite(0xF6), "failed to set default settings (100 samp/s, 3 byte packets)");
    onFail(mouseWrite(0xF4), "failed to start sending mouse data");

    commandWrite(0xAE);
    Serial::write("Mouse: ready\n");
}

void Mouse::onEvent() {
    (void)mouseEvents.push(inByte(DATA));
}

bool Mouse::poll(Event &out) {
    byte b;
    while (mouseEvents.pop(b)) 
        if (feed(b, out)) return true;
    return false;
}

#undef onFail