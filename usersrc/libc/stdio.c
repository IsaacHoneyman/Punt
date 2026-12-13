// #include <stdio.h>
// #include <stdint.h>
// #include <string.h>
// #include <unistd.h>

// // --- Sinks ---

// typedef void (*Sink)(char c, void* ctx);

// typedef struct {
//     char* buf;
//     size_t size;
//     size_t pos;
// } BufferSink;

// static void bufferPut(char c, void* ctx) {
//     BufferSink* s = ctx;
//     if (s->pos + 1 < s->size) s->buf[s->pos] = c;
//     s->pos++;
// }

// typedef struct {
//     char data[128];
//     size_t used;
//     bool failed;
// } FdSink;

// static void fdFlush(FdSink* s) {
//     if (s->used > 0 && write(1, s->data, s->used) < 0) s->failed = true;
//     s->used = 0;
// }

// static void fdPut(char c, void* ctx) {
//     FdSink* s = ctx;
//     s->data[s->used++] = c;
//     if (s->used == sizeof s->data) fdFlush(s);
// }

// // ---- Formatter ----

// typedef struct {
//     Sink put;
//     void* ctx;
//     int count; // characters produced
// } Out;

// static void emit(Out* out, char c) {
//     out->put(c, out->ctx);
//     out->count++;
// }

// static void emitRepeat(Out* out, char c, int n) {
//     for (int i = 0; i < n; ++i) emit(out, c);
// }

// typedef enum { LenInt, LenChar, LenShort, LenLong, LenLongLong, LenSize, LenMax } Length;

// typedef struct {
//     bool left;     // '-': pad on the right
//     bool zero;     // '0': pad numbers with zeros
//     bool plus;     // '+': always print a sign
//     bool space;    // ' ': space where a + would go
//     bool alt;      // '#': 0x prefix for %x
//     int width;     // minimum field width, 0 = none
//     int precision; // -1 = none; min digits for numbers, max characters for %s
//     Length length;
// } Spec;

// static int64_t getSigned(va_list* ap, Length length) {
//     switch (length) {
//         case LenChar:     return (signed char)va_arg(*ap, int);
//         case LenShort:    return (short)va_arg(*ap, int);
//         case LenLong:     return va_arg(*ap, long);
//         case LenLongLong: return va_arg(*ap, long long);
//         case LenSize:     return va_arg(*ap, ssize_t);
//         case LenMax:      return va_arg(*ap, intmax_t);
//         default:          return va_arg(*ap, int);
//     }
// }

// static uint64_t getUnsigned(va_list* ap, Length length) {
//     switch (length) {
//         case LenChar:     return (unsigned char)va_arg(*ap, unsigned);
//         case LenShort:    return (unsigned short)va_arg(*ap, unsigned);
//         case LenLong:     return va_arg(*ap, unsigned long);
//         case LenLongLong: return va_arg(*ap, unsigned long long);
//         case LenSize:     return va_arg(*ap, size_t);
//         case LenMax:      return va_arg(*ap, uintmax_t);
//         default:          return va_arg(*ap, unsigned);
//     }
// }

// static void emitNumber(Out* out, const Spec* spec, uint64_t value, unsigned base, bool upper,
//                        const char* prefix) {
//     const char* digitChars = upper ? "0123456789ABCDEF" : "0123456789abcdef";
//     char digits[24]; // 2^64 is 20 decimal digits, 22 octal
//     int digitCount = 0;
//     if (!(value == 0 && spec->precision == 0)) { // C rule: %.0d of 0 prints no digits
//         do {
//             digits[digitCount++] = digitChars[value % base];
//             value /= base;
//         } while (value);
//     }

//     int prefixLen = (int)strlen(prefix);
//     int zeros = spec->precision > digitCount ? spec->precision - digitCount : 0;
//     int total = prefixLen + zeros + digitCount;
//     if (spec->zero && !spec->left && spec->precision < 0 && spec->width > total) {
//         zeros += spec->width - total; // zeros go after the sign: %05d of -42 is -0042
//         total = spec->width;
//     }
//     int pad = spec->width > total ? spec->width - total : 0;

//     if (!spec->left) emitRepeat(out, ' ', pad);
//     for (int i = 0; i < prefixLen; ++i) emit(out, prefix[i]);
//     emitRepeat(out, '0', zeros);
//     while (digitCount > 0) emit(out, digits[--digitCount]); // stored last digit first
//     if (spec->left) emitRepeat(out, ' ', pad);
// }

// static void emitText(Out* out, const Spec* spec, const char* s, int len) {
//     int pad = spec->width > len ? spec->width - len : 0;
//     if (!spec->left) emitRepeat(out, ' ', pad);
//     for (int i = 0; i < len; ++i) emit(out, s[i]);
//     if (spec->left) emitRepeat(out, ' ', pad);
// }

// static int format(Sink put, void* ctx, const char* fmt, va_list args) {
//     Out out = {put, ctx, 0};
//     va_list ap;
//     va_copy(ap, args);

//     while (*fmt) {
//         if (*fmt != '%') {
//             emit(&out, *fmt++);
//             continue;
//         }
//         const char* start = fmt++; 
//         Spec spec = {.precision = -1, .length = LenInt};

//         // flags
//         for (;; ++fmt) {
//             if (*fmt == '-') spec.left = true;
//             else if (*fmt == '0') spec.zero = true;
//             else if (*fmt == '+') spec.plus = true;
//             else if (*fmt == ' ') spec.space = true;
//             else if (*fmt == '#') spec.alt = true;
//             else break;
//         }

//         // width: digits, or * to take it from the arguments (negative means left-align)
//         if (*fmt == '*') {
//             spec.width = va_arg(ap, int);
//             if (spec.width < 0) {
//                 spec.left = true;
//                 spec.width = -spec.width;
//             }
//             ++fmt;
//         } else {
//             while (*fmt >= '0' && *fmt <= '9') spec.width = spec.width * 10 + (*fmt++ - '0');
//         }

//         // precision: .digits or .* (a negative * means none)
//         if (*fmt == '.') {
//             ++fmt;
//             spec.precision = 0;
//             if (*fmt == '*') {
//                 spec.precision = va_arg(ap, int);
//                 if (spec.precision < 0) spec.precision = -1;
//                 ++fmt;
//             } else {
//                 while (*fmt >= '0' && *fmt <= '9') spec.precision = spec.precision * 10 + (*fmt++ - '0');
//             }
//         }

//         // length
//         if (*fmt == 'h') {
//             ++fmt;
//             spec.length = LenShort;
//             if (*fmt == 'h') { ++fmt; spec.length = LenChar; }
//         } else if (*fmt == 'l') {
//             ++fmt;
//             spec.length = LenLong;
//             if (*fmt == 'l') { ++fmt; spec.length = LenLongLong; }
//         } else if (*fmt == 'z') {
//             ++fmt;
//             spec.length = LenSize;
//         } else if (*fmt == 'j') {
//             ++fmt;
//             spec.length = LenMax;
//         }

//         char conversion = *fmt;
//         if (conversion) ++fmt;

//         switch (conversion) {
//             case 'd':
//             case 'i': {
//                 int64_t v = getSigned(&ap, spec.length);
//                 uint64_t magnitude = v < 0 ? 0 - (uint64_t)v : (uint64_t)v;
//                 const char* sign = v < 0 ? "-" : spec.plus ? "+" : spec.space ? " " : "";
//                 emitNumber(&out, &spec, magnitude, 10, false, sign);
//                 break;
//             }
//             case 'u':
//                 emitNumber(&out, &spec, getUnsigned(&ap, spec.length), 10, false, "");
//                 break;
//             case 'x':
//             case 'X': {
//                 uint64_t v = getUnsigned(&ap, spec.length);
//                 const char* prefix = spec.alt && v ? (conversion == 'x' ? "0x" : "0X") : "";
//                 emitNumber(&out, &spec, v, 16, conversion == 'X', prefix);
//                 break;
//             }
//             case 'o':
//                 emitNumber(&out, &spec, getUnsigned(&ap, spec.length), 8, false, spec.alt ? "0" : "");
//                 break;
//             case 'p':
//                 emitNumber(&out, &spec, (uintptr_t)va_arg(ap, void*), 16, false, "0x");
//                 break;
//             case 'c': {
//                 char c = (char)va_arg(ap, int); // char arguments arrive promoted to int
//                 emitText(&out, &spec, &c, 1);
//                 break;
//             }
//             case 's': {
//                 const char* s = va_arg(ap, const char*);
//                 if (!s) s = "(null)";
//                 // with a precision, the string need not be NUL-terminated, so don't strlen it
//                 int len = 0;
//                 while (s[len] && (spec.precision < 0 || len < spec.precision)) ++len;
//                 emitText(&out, &spec, s, len);
//                 break;
//             }
//             case '%':
//                 emit(&out, '%');
//                 break;
//             default: // unknown conversion, or the string ended after '%': print it as written
//                 while (start < fmt) emit(&out, *start++);
//                 break;
//         }
//     }

//     va_end(ap);
//     return out.count;
// }

// // ---- Public functions ----

// int vsnprintf(char* buf, size_t size, const char* fmt, va_list args) {
//     BufferSink sink = {buf, size, 0};
//     int n = format(bufferPut, &sink, fmt, args);
//     if (size > 0) buf[sink.pos < size ? sink.pos : size - 1] = '\0';
//     return n;
// }

// int snprintf(char* buf, size_t size, const char* fmt, ...) {
//     va_list args;
//     va_start(args, fmt);
//     int n = vsnprintf(buf, size, fmt, args);
//     va_end(args);
//     return n;
// }

// int vprintf(const char* fmt, va_list args) {
//     FdSink sink;
//     sink.used = 0;
//     sink.failed = false;
//     int n = format(fdPut, &sink, fmt, args);
//     fdFlush(&sink);
//     return sink.failed ? EOF : n;
// }

// int printf(const char* fmt, ...) {
//     va_list args;
//     va_start(args, fmt);
//     int n = vprintf(fmt, args);
//     va_end(args);
//     return n;
// }

// int putchar(int c) {
//     unsigned char byte = (unsigned char)c;
//     return write(1, &byte, 1) < 0 ? EOF : byte;
// }

// int puts(const char* s) {
//     if (write(1, s, strlen(s)) < 0 || write(1, "\n", 1) < 0) return EOF;
//     return 0;
// }
