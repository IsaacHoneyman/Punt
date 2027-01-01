#include "desktop.h"
#include "draw.h"
#include "font.h"
#include "inter_process.h"
#include "system_call_codes.h"
#include "punt.h"
#include "system_info.h"
#include "util.h"
#include <keys.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static AppWindow window;
static constexpr uint8_t SCALE = 2;
static constexpr uint8_t FONT_WIDTH = 8 * SCALE, FONT_HEIGHT = 16 * SCALE;
static constexpr uint8_t LINE_WIDTH = 80, LINE_HEIGHT = 20;
static constexpr uint8_t PADDING_X = 12, PADDING_Y = 6;
static constexpr uint32_t MAX_LINES = 500, MAX_INPUT = 256, MAX_HISTORY = 32, SCROLL_LINES = 3;

static constexpr colour BACKGROUND_COLOUR = 0x121824;
static constexpr colour TEXT_COLOUR       = 0xF3F4F6;
static constexpr colour RESPONSE_COLOUR   = 0xEAB308;
static constexpr colour PROMPT_COLOUR     = 0x8B7FD6;

typedef struct {
    char data[LINE_WIDTH + 1];
    bool response;
    bool prompt;
} Line;

static Line lines[MAX_LINES];
static uint32_t row, column, scroll;
static bool responding;

static char input[MAX_INPUT];
static uint32_t inputLength;

static char history[MAX_HISTORY][MAX_INPUT];
static uint32_t historyCount, historyPosition;

static Line* lineAt(uint32_t i) { return &lines[i % MAX_LINES]; }

static uint32_t bottomTop() { return row < LINE_HEIGHT ? 0 : row - LINE_HEIGHT + 1; }

static uint32_t maxScroll() {
    uint32_t oldest = row < MAX_LINES ? 0 : row - MAX_LINES + 1;
    return bottomTop() - oldest;
}

static void putChar(char c) {
    if (c == '\n' || column == LINE_WIDTH) {
        column = 0;
        ++row;
        *lineAt(row) = (Line){};
    }
    if (c == '\n') return;
    lineAt(row)->response = responding;
    lineAt(row)->data[column++] = c < ' ' || c > '~' ? '.' : c;
}

static void removeChar() {
    if (column == 0) {
        --row;
        column = LINE_WIDTH;
    }
    lineAt(row)->data[--column] = '\0';
}

static void putText(const char* text) {
    for (; *text; ++text) putChar(*text);
}

static void putPrompt() {
    lineAt(row)->prompt = true;
    putText("> ");
}

[[gnu::format(printf, 1, 2)]]
static void respond(const char* fmt, ...) {
    char text[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);

    responding = true;
    putText(text);
    responding = false;
}

static void drawTerminal() {
    draw_rect(&window.canvas, 0, 0, window.canvas.width, window.canvas.height, BACKGROUND_COLOUR);
    uint32_t top = bottomTop() - scroll;
    for (uint32_t i = 0; i < LINE_HEIGHT && top + i <= row; ++i) {
        const Line* line = lineAt(top + i);
        int64_t y = PADDING_Y + FONT_HEIGHT * i;
        draw_text(&window.canvas, EVANS_MONO_FONT, line->data, PADDING_X, y, 
            line->response ? RESPONSE_COLOUR : TEXT_COLOUR, false, SCALE);
        if (line->prompt) draw_text(&window.canvas, EVANS_MONO_FONT, ">", PADDING_X, y, PROMPT_COLOUR, false, SCALE);
    }

    present_window(&window);
}

static void typeChar(char c) {
    if (inputLength == MAX_INPUT - 1) return;
    input[inputLength++] = c;
    putChar(c);
}

static void eraseChar() {
    if (inputLength == 0) return;
    --inputLength;
    removeChar();
}

static void replaceInput(const char* text) {
    while (inputLength) eraseChar();
    for (; *text; ++text) typeChar(*text);
}

static void historyUp() {
    if (historyPosition == 0 || historyCount - historyPosition == MAX_HISTORY) return;
    --historyPosition;
    replaceInput(history[historyPosition % MAX_HISTORY]);
}

static void historyDown() {
    if (historyPosition == historyCount) return;
    ++historyPosition;
    replaceInput(historyPosition == historyCount ? "" : history[historyPosition % MAX_HISTORY]);
}

static void clear() {
    memset(lines, 0, sizeof(lines));
    row = 0;
    column = 0;
}

static void uptime() {
    uint64_t seconds = uptime_ms() / 1000;
    respond("%dm %ds\n", (int)(seconds / 60), (int)(seconds % 60));
}

static void cat(const char* path) {
    int fd = open(path);
    if (fd < 0) { respond("no file called '%s'\n", path); return; }

    char buf[512];
    ssize_t count;
    responding = true;
    while ((count = read(fd, buf, sizeof(buf))) > 0)
        for (ssize_t i = 0; i < count; ++i) putChar(buf[i]);
    if (column) putChar('\n');
    responding = false;
    close(fd);
}

static void run(const char* command) {
    int64_t pid = spawn(command);
    if (pid == PuntNoProgram) respond("no program called '%s'\n", command);
    else if (pid < 0) respond("could not start '%s', error %d\n", command, (int)pid);
    else respond("started process %d\n", (int)pid);
}

static void memory() {
    MemoryInfo info;
    if (memory_info(&info) < 0) respond("memory sys call failed");
    else respond("used %lu KiB / %lu KiB (%lu%%)\n", 
        info.usedBytes / 1024, info.totalBytes / 1024, info.usedBytes * 100 / info.totalBytes);
}

static void file() {
    FileInfo info;
    respond("%-48s%12s  %s\n", "NAME", "SIZE", "TYPE");
    for (uint64_t i = 0; file_info(&info, i) == PuntNoError; ++i)
        respond("%-48.48s%12lu  %s\n", info.name, info.size, info.isProgram ? "Program" : "Unknown");
}

static void processes() {
    ProcessInfo info;
    respond("  ID  PARENT  STATE       CPU MS   MEM KIB  HEAP KIB  MAIL  NAME\n");
    for (uint64_t i = 0; process_info(&info, i) == PuntNoError; ++i)
        respond("%4lu%8lu  %-8s%10lu%10lu%10lu%6u  %.20s\n", info.id, info.parentId, info.state,
            info.cpuTicks, info.mem / 1024, info.heap / 1024, info.mail, info.name);
}

static void runCommand() {
    char* args = strchr(input, ' ');
    if (args) *args++ = '\0';
    else args = "";

    if (!*input) return;
    if (!strcmp(input, "help")) respond(
        "help           show this list\n"
        "echo <text>    print text\n"
        "clear          clear the terminal\n"
        "uptime         time since Punt started\n"
        "cat <file>     print a file\n"
        "run <program>  start a program\n"
        "mem            display memory information\n"
        "ls             display all files\n"
        "ps             display all processes\n"
        "exit           close the terminal\n"
        "\n"
        "Up / Down for previous commands, Shift + Up / Down to scroll\n");
    else if (!strcmp(input, "echo")) respond("%s\n", args);
    else if (!strcmp(input, "clear")) clear();
    else if (!strcmp(input, "uptime")) uptime();
    else if (!strcmp(input, "cat")) cat(args);
    else if (!strcmp(input, "run")) run(args);
    else if (!strcmp(input, "mem")) memory();
    else if (!strcmp(input, "ls")) file();
    else if (!strcmp(input, "ps")) processes();
    else if (!strcmp(input, "exit")) exit(0);
    else respond("unknown command '%s', try help\n", input);
}

static void enter() {
    input[inputLength] = '\0';
    if (inputLength) memcpy(history[historyCount++ % MAX_HISTORY], input, inputLength + 1);
    historyPosition = historyCount;

    putChar('\n');
    runCommand();
    inputLength = 0;
    putPrompt();
}

static void childExited(uint64_t pid) {
    int64_t code;
    wait_pid(pid, &code);

    putChar('\n');
    respond("process %d exited with code %d\n", (int)pid, (int)code);
    putPrompt();
    input[inputLength] = '\0';
    putText(input);
}

static void keyPressed(uint64_t key, char c, bool shift) {
    if (shift && key == KeyUp) { scroll = min(scroll + SCROLL_LINES, maxScroll()); return; }
    if (shift && key == KeyDown) { scroll = max((int64_t)scroll - SCROLL_LINES, 0); return; }

    if (key == KeyUp) historyUp();
    else if (key == KeyDown) historyDown();
    else if (key == KeyBackspace) eraseChar();
    else if (c == '\n') enter();
    else if (c >= ' ' && c <= '~') typeChar(c);
    else return;
    scroll = 0;
}

int main() {
    if (!init_app()) return PuntScaredAndAlone;

    int64_t result = create_window(&window, FONT_WIDTH * LINE_WIDTH + PADDING_X * 2, 
        FONT_HEIGHT * LINE_HEIGHT + PADDING_Y * 2, "Terminal");
    if (result < 0) return result;
    result = allow_window_maximise(&window, false);
    if (result < 0) return result;

    putPrompt();
    drawTerminal();

    PuntMessage msg;
    for (;;) {
        result = wait_event(&msg, 1000);
        if (result == PuntTimeout) continue;
        if (result < 0) return result;

        switch (msg.type) {
            case TerminateWindow:
                return PuntNoError;
            case PuntChildExited:
                childExited(msg.data[0]);
                scroll = 0;
                drawTerminal();
                break;
            case KeyEvent:
                if (!msg.data[2]) break;
                keyPressed(msg.data[0], msg.data[1], msg.data[3] & PUNT_MOD_SHIFT);
                drawTerminal();
                break;
        }
    }

    return PuntNoError;
}
