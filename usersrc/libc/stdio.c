#include <__stdarg_va_list.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct FILE {
    int fd;
};

static FILE FD1 = {.fd = 1}, FD2 = {.fd = 2};
FILE* stdout = &FD1, *stderr = &FD2;

// --- Sinks ---

typedef void (*Sink)(char c, void* context);

typedef struct {
    char* buffer;
    size_t size;
    size_t pos;
} BufferContext;

static void bufferPut(char c, void* context) {
    BufferContext* bc = context;
    if (bc->pos + 1 < bc->size) bc->buffer[bc->pos++] = c;
}

static constexpr int FDC_BUFFER_SIZE = 128;

typedef struct {
    int fd;
    char data[FDC_BUFFER_SIZE];
    size_t used;
    bool failed;
} FileDescriptorContext;

static void fdFlush(FileDescriptorContext* fdc) {
    if (fdc->used > 0 && write(fdc->fd, fdc->data, fdc->used) < 0) fdc->failed = true;
    fdc->used = 0;
}

static void fdPut(char c, void* context) {
    FileDescriptorContext* fdc = context;
    fdc->data[fdc->used++] = c;
    if (fdc->used == FDC_BUFFER_SIZE) fdFlush(fdc);
}

// --- Formatter ---

typedef struct {
    Sink sink;
    void* sinkContext;
    int count; // chars produced
} Output;

/*
Format is defined %[flags][width][.precision][length]conversion
Flags:
'-', right pad
'0', pad numbers with 0, ignored if '-'
'+', always sign numbers
' ', pad positive numbers with ' ', beaten by '+;
'#', x/X -> 0x/X for hex, b/B -> bin 0b/0B, o -> 0 for octal (when non zero)

Width: min, either denary number or * to read int, -* means right pad same as - flag

Precision: . followed by digits * means to read int - means no precision (min for numbers)
*/

static constexpr char FLAG_CHARS[5] = {'-', '0', '+', ' ', '#'};
typedef enum { Char, Short, Int, Long, LongLong, Size, Max } Length;

static intmax_t getSigned(va_list* argP, Length length) {
    switch (length) {
        case Char: return (signed char)va_arg(*argP, int);
        case Short: return (short)va_arg(*argP, int);
        case Int: return va_arg(*argP, int);
        case Long: return va_arg(*argP, long);
        case LongLong: return va_arg(*argP, long long);
        case Size: return va_arg(*argP, ssize_t);
        case Max: return va_arg(*argP, intmax_t);
    }
    return 0;
}

static uintmax_t getUnsigned(va_list* argP, Length length) {
    switch (length) {
        case Char: return (unsigned char)va_arg(*argP, unsigned);
        case Short: return (unsigned short)va_arg(*argP, unsigned);
        case Int: return va_arg(*argP, unsigned);
        case Long: return va_arg(*argP, unsigned long);
        case LongLong: return va_arg(*argP, unsigned long long);
        case Size: return va_arg(*argP, size_t);
        case Max: return va_arg(*argP, uintmax_t);
    }
    return 0; // unreachable: every Length is handled
}

typedef struct {
    uint8_t flags;
    int width; // 0 means none, min width
    int precision; // -1 means none
    Length length;
} Format;

static void put(Output* out, char c) {
    out->sink(c, out->sinkContext);
    ++out->count;
}

static void putN(Output* out, char c, size_t n) {
    for (size_t i = 0; i < n; ++i) put(out, c);
}

static void putNumber(Output* out, const Format* fmt, uintmax_t value, uint8_t base, bool upper, const char* prefix) {
    const char* digitChars = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char digits[sizeof(uintmax_t) * 8];
    int digitCount = 0;
    if (!(value == 0 && fmt->precision == 0)) { // 0 prints no digits with precision 0
        do {
            digits[digitCount++] = digitChars[value % base];
            value /= base;
        } while (value);
    }

    int prefixLen = (int)strlen(prefix);
    int zeros = fmt->precision > digitCount ? fmt->precision - digitCount : 0;
    int total = prefixLen + zeros + digitCount;
    if ((fmt->flags & 0b11) == 0b10 && fmt->precision < 0 && fmt->width > total) { // pad nums with 0
        zeros += fmt->width - total;
        total = fmt->width;
    }
    int pad = fmt->width > total ? fmt->width - total : 0;

    if (!(fmt->flags & 1)) putN(out, ' ', pad);
    for (int i = 0; i < prefixLen; ++i) put(out, prefix[i]);
    putN(out, '0', zeros);
    while (digitCount > 0) put(out, digits[--digitCount]);
    if (fmt->flags & 1) putN(out, ' ', pad);
}

static void putText(Output* out, const Format* fmt, const char* s, int len) {
    int pad = fmt->width > len ? fmt->width - len : 0;
    if (!(fmt->flags & 1)) putN(out, ' ', pad);
    for (int i = 0; i < len; ++i) put(out, s[i]);
    if (fmt->flags & 1) putN(out, ' ', pad);
}

static int format(Sink sink, void* sinkContext, const char* s, va_list args) {
    Output out = (Output){sink, sinkContext, 0};
    va_list argP; va_copy(argP, args);

    while (*s) {
        if (*s != '%') { // normal chars
            put(&out, *s++);
            continue;
        }

        const char* fStart = s++;
        Format fmt = (Format){0, 0, -1, Int};

        // flags
        for (;; ++s) {
            bool found = false;
            for (size_t i = 0; i < sizeof(FLAG_CHARS); ++i) {
                if (*s == FLAG_CHARS[i]) {
                    fmt.flags |= (1 << i);
                    found = true;
                }
            }
            if (!found) break; // finished with flags
        }

        // width
        if (*s == '*') {
            fmt.width = va_arg(argP, int);
            if (fmt.width < 0) {
                fmt.flags |= 1; // left pad flag
                fmt.width = -fmt.width;
            }
            ++s;
        }
        else {
            while (*s >= '0' && *s <= '9') 
                fmt.width = fmt.width * 10 + (*s++ - '0'); 
        }

        // precision
        if (*s == '.') {
            ++s;
            if (*s == '*') {
                fmt.precision = va_arg(argP, int);
                if (fmt.precision < 0) fmt.precision = -1;
                ++s;
            }
            else {
                fmt.precision = 0;
                while (*s >= '0' && *s <= '9')
                    fmt.precision = fmt.precision * 10 + (*s++ - '0');
            }
        }

        // length
        switch (*s) {
            case 'h':
                fmt.length = *++s == 'h' ? ++s, Char : Short;
                break;
            case 'l':
                fmt.length = *++s == 'l' ? ++s, LongLong : Long;
                break;
            case 'z':
                fmt.length = Size; ++s;
                break;
            case 'j':
                fmt.length = Max; ++s;
                break;
        }

        // conversion
        switch (*s) {
            case 'd': case 'i': {
                intmax_t v = getSigned(&argP, fmt.length);
                uintmax_t mag = v < 0 ? 0 - (uintmax_t)v : (uintmax_t)v; // -v overflows for INTMAX_MIN
                const char* sign = v < 0 ? "-" : ((fmt.flags >> 2) & 1) ? "+" : ((fmt.flags >> 3) & 1) ? " " : "";
                putNumber(&out, &fmt, mag, 10, false, sign);
                break; 
            }
            case 'u': 
                putNumber(&out, &fmt, getUnsigned(&argP, fmt.length), 10, false, "");
                break;
            case 'x': case 'X': {
                uintmax_t v = getUnsigned(&argP, fmt.length);
                const char* prefix = ((fmt.flags >> 4) & 1) && v ? (*s == 'x' ? "0x" : "0X") : ""; // no prefix for 0
                putNumber(&out, &fmt, v, 16, *s == 'X', prefix);
                break;
            }
            case 'o': {
                uintmax_t v = getUnsigned(&argP, fmt.length);
                putNumber(&out, &fmt, v, 8, false, ((fmt.flags >> 4) & 1) && v ? "0" : "");
                break;
            }
            case 'b': case 'B': {
                uintmax_t v = getUnsigned(&argP, fmt.length);
                const char* prefix = ((fmt.flags >> 4) & 1) && v ? (*s == 'b' ? "0b" : "0B") : ""; // no prefix for 0
                putNumber(&out, &fmt, v, 2, *s == 'B', prefix);
                break;
            }
            case 'p':
                putNumber(&out, &fmt, (uintptr_t)va_arg(argP, void*), 16, false, "0x");
                break;
            case 'c': {
                char c = (char)va_arg(argP, int);
                putText(&out, &fmt, &c, 1);
                break;
            }
            case 's': {
                const char* str = va_arg(argP, const char*);
                if (!str) str = "(null)";
                int len = 0;
                while (str[len] && (fmt.precision < 0 || len < fmt.precision)) ++len;
                putText(&out, &fmt, str, len);
                break;
            }
            case '%':
                put(&out, '%');
                break;
            default: // unknown, print as written (not the '\0' if the string ended mid-spec)
                while (fStart < s + (*s != '\0')) put(&out, *fStart++);
                break;
        }

        if (*s) ++s;
    }

    va_end(argP);
    return out.count;
}

// --- Output ---

int printf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = vprintf(fmt, args);
    va_end(args);
    return n;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, size, fmt, args);
    va_end(args);
    return n;
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list args) {
    BufferContext bc = {buf, size, 0};
    int n = format(bufferPut, &bc, fmt, args);
    if (size > 0) buf[bc.pos < size ? bc.pos : size - 1] = '\0';
    return n;
}

int vprintf(const char* fmt, va_list args) {
    return vfprintf(stdout, fmt, args);
}

int vfprintf(FILE* file, const char* fmt, va_list args) {
    FileDescriptorContext fdc = {.fd = file->fd, .used = 0, .failed = false};
    int n = format(fdPut, &fdc, fmt, args);
    fdFlush(&fdc);
    return fdc.failed ? EOF : n;
}

int fprintf(FILE *file, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = vfprintf(file, fmt, args);
    va_end(args);
    return n;
}

int putchar(int c) {
    unsigned char byte = (unsigned char)c;
    return write(1, &byte, 1) < 0 ? EOF : byte;
}

int putc(int c, FILE* file) {
    unsigned char byte = (unsigned char)c;
    return write(file->fd, &byte, 1) < 0 ? EOF : byte;
}

int puts(const char* s) {
    if (write(1, s, strlen(s)) < 0 || write(1, "\n", 1) < 0) return EOF;
    return 0;
}

int sscanf(const char* s, const char* fmt, ...) {
    int count = 0;
    va_list args;
    va_start(args, fmt);

    for (; *fmt; ++fmt) {
        if (*fmt == ' ') {
            while (*s == ' ') ++s;
        }
        else if (*fmt == '%') {
            int base = 0;
            switch (*++fmt) {
                case 'd': case 'i': base = 10; break;
                case 'x': base = 16; break;
                case 'o': base = 8; break;
            }
            if (base == 0) break;

            char* end;
            long value = strtol(s, &end, base);
            if (end == s) break;
            *va_arg(args, int*) = (int)value;
            s = end;
            ++count;
        }
        else if (*fmt == *s) ++s;
        else break;
    }

    va_end(args);
    return count;
}

// --- Input ---

static char inputBuffer[128];
static size_t inputPos, inputLen;

int getchar(void) {
    if (inputPos == inputLen) {
        ssize_t n = read(0, inputBuffer, sizeof inputBuffer);
        if (n <= 0) return EOF;
        inputPos = 0;
        inputLen = (size_t)n;
    }
    return (unsigned char)inputBuffer[inputPos++];
}

// --- Files ---

FILE* fopen(const char* path, const char* mode) {
    if (!mode || *mode != 'r') return NULL;
    int result = open(path);
    if (result < 0) return NULL;
    FILE* f = malloc(sizeof(FILE));
    if (!f) { close(result); return NULL; }
    *f = (FILE){.fd = result};
    return f;
}

size_t fread(void* out, size_t size, size_t count, FILE* file) {
    if (size == 0 || count == 0) return 0;
    ssize_t result = read(file->fd, out, size * count);
    if (result < 0) return 0;
    return result / size;
}

size_t fwrite(const void* data, size_t size, size_t count, FILE* file) {
    if (size == 0 || count == 0) return 0;
    ssize_t result = write(file->fd, data, size * count);
    if (result < 0) return 0;
    return result / size;
}

int fseek(FILE* file, long offset, int whence) {
    return lseek(file->fd, offset, whence) < 0 ? -1 : 0;
}

int fflush(FILE* file) { // output always flushes so doesnt do anything
    (void)file;
    return 0;
}

long ftell(FILE *file) {
    int64_t result = lseek(file->fd, 0, SEEK_CUR);
    return result < 0 ? -1 : result;
}

int fclose(FILE* file) {
    int result = close(file->fd);
    free(file);
    return result < 0 ? EOF : 0;
}

int remove(const char* path) { // wait for FAT to implement
    (void)path;
    return -1;
}

int rename(const char* from, const char* to) { // wait for FAT to implement
    (void)from, (void)to;
    return - 1;
}