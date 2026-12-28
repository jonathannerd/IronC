// A freestanding subset for diagnostics and simple data output.
// No locale, wide characters, floating point or positional arguments.
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "files.h"
static FILE standard[3] = {{0}, {1}, {2}};
FILE *stdin = &standard[0], *stdout = &standard[1], *stderr = &standard[2];

typedef struct {
    char *dst;
    size_t capacity;
    FILE *stream;
    int used, failed;
    char buffer[256];
    size_t count;
} Output;

static void flush(Output *p) {
    int i = 0;
    while (i < p->used) {
        long n = write(p->stream->fd, p->buffer + i, p->used - i);
        if (n <= 0) {
            p->failed = 1;
            return;
        }
        i += n;
    }
    p->used = 0;
}
static void add(Output *p, char c) {
    if (p->failed)
        return;
    if (p->stream) {
        p->buffer[p->used++] = c;
        if (p->used == 256)
            flush(p);
    } else if (p->count + 1 < p->capacity) {
        p->dst[p->count] = c;
    }
    p->count++;
}
static int decimal(const char **s) {
    int value = 0;
    while (**s >= '0' && **s <= '9') {
        int digit = *(*s)++ - '0';
        if (value > (INT_MAX - digit) / 10)
            return -1;
        value = value * 10 + digit;
    }
    return value;
}
static int format(Output *p, const char *s, va_list ap) {
    while (*s && !p->failed) {
        if (*s != '%') {
            add(p, *s++);
            continue;
        }
        s++;
        if (*s == '%') {
            add(p, *s++);
            continue;
        }
        int left = *s == '-';
        if (left)
            s++;
        int plus = *s == '+';
        if (plus)
            s++;
        int zero = !left && *s == '0';
        int width = decimal(&s), precision = -1;
        if (width < 0)
            return -1;
        if (*s == '.') {
            s++;
            if (*s == '*') {
                precision = va_arg(ap, int);
                s++;
            } else {
                precision = decimal(&s);
                if (precision < 0)
                    return -1;
            }
        }
        int length = 0;
        if (*s == 'z') {
            length = 1;
            s++;
        } else if (*s == 'l') {
            length = 1;
            s++;
            if (*s == 'l') {
                length = 2;
                s++;
            }
        }
        char code = *s++;
        if (code == 's' && !length) {
            const char *t = va_arg(ap, const char *);
            int n = 0;
            while ((precision < 0 || n < precision) && t[n])
                n++;
            while (!left && width-- > n)
                add(p, ' ');
            for (int i = 0; i < n; i++)
                add(p, t[i]);
            while (left && width-- > n)
                add(p, ' ');
        } else if (code == 'c' && !length) {
            while (!left && width-- > 1)
                add(p, ' ');
            add(p, va_arg(ap, int));
            while (left && width-- > 1)
                add(p, ' ');
        } else {
            int neg = 0, base = 10;
            unsigned long v;
            if (code == 'i' || code == 'd') {
                long x = length == 2 ? va_arg(ap, long long)
                         : length    ? va_arg(ap, long)
                                     : va_arg(ap, int);
                neg = x < 0;
                v = neg ? 0UL - (unsigned long)x : (unsigned long)x;
            } else if (code == 'u' || code == 'x' || code == 'X' || code == 'o') {
                base = code == 'u' ? 10 : code == 'o' ? 8 : 16;
                v = length == 2 ? va_arg(ap, unsigned long long)
                    : length    ? va_arg(ap, unsigned long)
                                : va_arg(ap, unsigned int);
            } else
                return -1;
            char digits[32];
            int n = 0;
            const char *alphabet = code == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            if (v || precision != 0) {
                do {
                    digits[n++] = alphabet[v % base];
                    v /= base;
                } while (v);
            }
            width -= neg || plus;
            int actual = precision > n ? precision : n;
            if (!left && (!zero || precision >= 0)) {
                while (width-- > actual)
                    add(p, ' ');
            }
            if (neg)
                add(p, '-');
            else if (plus)
                add(p, '+');
            if (zero && precision < 0)
                precision = width;
            while (precision > n) {
                add(p, '0');
                precision--;
            }
            while (n)
                add(p, digits[--n]);
            while (left && width-- > actual)
                add(p, ' ');
        }
    }
    if (p->stream && !p->failed)
        flush(p);
    return p->failed || p->count > INT_MAX ? -1 : (int)p->count;
}
int vsnprintf(char *dst, size_t n, const char *fmt, va_list ap) {
    Output out = {0};
    out.dst = dst;
    out.capacity = n;
    int result = format(&out, fmt, ap);
    if (n)
        dst[out.count < n ? out.count : n - 1] = 0;
    return result;
}
int snprintf(char *dst, size_t n, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vsnprintf(dst, n, fmt, ap);
    va_end(ap);
    return result;
}
int vfprintf(FILE *stream, const char *fmt, va_list ap) {
    Output out = {0};
    out.stream = stream;
    return format(&out, fmt, ap);
}
int fprintf(FILE *stream, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vfprintf(stream, fmt, ap);
    va_end(ap);
    return result;
}
int printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vfprintf(stdout, fmt, ap);
    va_end(ap);
    return result;
}
