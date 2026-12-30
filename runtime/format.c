// A freestanding subset for diagnostics and simple data output.
// C locale only. No positional arguments.
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>

#include "files.h"
static FILE standard[3] = {{0}, {.fd = 1, .writable = 1}, {.fd = 2, .writable = 1}};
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
    if (p->used && fwrite(p->buffer, 1, p->used, p->stream) != (size_t)p->used)
        p->failed = 1;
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
// Padding can be very large with snprintf. Only touch the bytes which fit.
static void repeat(Output *p, char c, long count) {
    if (count <= 0 || p->failed)
        return;
    if (p->stream) {
        while (count-- && !p->failed)
            add(p, c);
    } else {
        if (p->count + 1 < p->capacity) {
            size_t room = p->capacity - 1 - p->count;
            memset(p->dst + p->count, c, room < (size_t)count ? room : (size_t)count);
        }
        p->count += count;
    }
}

typedef struct {
    int left, plus, space, zero, alt, width, precision;
} Format;

// Exact base-ten digits of sig * 2^power. The largest possible significand
// times 5^16445 has fewer than 11520 digits. Grouping powers makes the
// inner loop one multiply per nine decimal digits, with a 64-bit carry.
static int decimal_digits(char *digits, unsigned long sig, int power, int *point) {
    if (!sig) {
        *point = 1;
        digits[0] = '0';
        return 1;
    }
    while (power < 0 && !(sig & 1)) {
        sig >>= 1;
        power++;
    }
    unsigned limb[1280];
    int n = 0;
    while (sig) {
        limb[n++] = sig % 1000000000;
        sig /= 1000000000;
    }
    int scale = power < 0 ? -power : 0;
    while (power) {
        unsigned m = 1;
        if (power < 0) {
            for (int j = 0; j < 12 && power; j++, power++)
                m *= 5;
        } else {
            int shift = power > 29 ? 29 : power;
            m <<= shift;
            power -= shift;
        }
        unsigned long carry = 0;
        for (int j = 0; j < n; j++) {
            carry += (unsigned long)limb[j] * m;
            limb[j] = carry % 1000000000;
            carry /= 1000000000;
        }
        if (carry)
            limb[n++] = carry;
    }
    int used = 0;
    while (n) {
        unsigned word = limb[--n];
        for (unsigned divisor = 100000000; divisor; divisor /= 10) {
            unsigned d = word / divisor;
            if (used || d)
                digits[used++] = '0' + d;
            word %= divisor;
        }
    }
    *point = used - scale;
    return used;
}
static int round_digits(char *digits, int len, long keep, int *point) {
    if (keep >= len)
        return len;
    if (keep >= 0) {
        int up = digits[keep] > '5';
        if (digits[keep] == '5') {
            up = keep && (digits[keep - 1] & 1);
            for (int i = keep + 1; i < len && !up; i++)
                up = digits[i] != '0';
        }
        if (up) {
            int i = keep;
            while (i && digits[i - 1] == '9')
                i--;
            if (i) {
                digits[i - 1]++;
                return i;
            }
            (*point)++;
            digits[0] = '1';
            return 1;
        }
        if (keep)
            return (int)keep;
    }
    *point = 1;
    digits[0] = '0';
    return 1;
}
// The first nibble is the leading hexadecimal digit. Keep any carry in
// that digit unless it rolls from f to 10 (possible for long double).
static int hex_digits(char *digits, unsigned long sig, int precision, int *exp, int upper) {
    if (precision >= 0 && precision < 15) {
        int shift = 60 - 4 * precision;
        unsigned long unit = 1UL << shift, low = sig & (unit - 1);
        sig -= low;
        if (low > unit / 2 || (low == unit / 2 && (sig & unit))) {
            sig += unit;
            if (!sig) {
                sig = 1UL << 60;
                *exp += 4;
            }
        }
    }
    const char *alphabet = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    int count = 0;
    do {
        digits[count++] = alphabet[sig >> 60];
        sig <<= 4;
    } while (sig);
    return count;
}
// Emit a slice of the significant digit string, filling either side with zero.
static void slice_digits(Output *p, char *digits, int n, int begin, long count) {
    if (begin < 0) {
        long zeros = -begin;
        if (zeros > count)
            zeros = count;
        repeat(p, '0', zeros);
        begin = 0;
        count -= zeros;
    }
    while (count > 0 && begin < n) {
        add(p, digits[begin++]);
        count--;
    }
    repeat(p, '0', count);
}
static void print_real(Output *p, Format *f, int code, int ext, va_list ap) {
    unsigned long sig;
    int sign, exponent, special, nan;
    if (ext) {
        long double value = va_arg(ap, long double);
        unsigned short se;
        memcpy(&sig, &value, 8);
        memcpy(&se, (char *)&value + 8, 2);
        sign = se >> 15;
        int field = se & 32767;
        special = field == 32767;
        nan = sig != (1UL << 63);
        exponent = (field ? field : 1) - 16383 - 3;
    } else {
        double value = va_arg(ap, double);
        unsigned long u;
        memcpy(&u, &value, 8);
        sign = u >> 63;
        int field = (u >> 52) & 2047;
        sig = (u & 0xfffffffffffffUL) << 8;
        special = field == 2047;
        nan = sig != 0;
        if (field)
            sig |= 1UL << 60;
        exponent = (field ? field : 1) - 1023;
    }
    int upper = code >= 'A' && code <= 'Z';
    if (upper)
        code += 'a' - 'A';
    int prefix = sign ? '-' : f->plus ? '+' : f->space ? ' ' : 0;
    long width = f->width - (prefix != 0);
    if (special) {
        const char *s = nan ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");
        if (!f->left)
            repeat(p, ' ', width - 3);
        if (prefix)
            add(p, prefix);
        for (int j = 0; j < 3; j++)
            add(p, s[j]);
        if (f->left)
            repeat(p, ' ', width - 3);
        return;
    }
    char digits[11520], suffix[12];
    int point = 1, len, hex = code == 'a', scientific = code == 'e';
    long precision = f->precision;
    if (hex) {
        if (!sig)
            exponent = 0;
        len = hex_digits(digits, sig, f->precision, &exponent, upper);
        if (precision < 0)
            precision = len - 1;
    } else {
        if (precision < 0)
            precision = 6;
        if (code == 'g' && !precision)
            precision = 1;
        len = decimal_digits(digits, sig, exponent - 60, &point);
        long keep = precision + (code == 'f' ? point : scientific);
        len = round_digits(digits, len, keep, &point);
        exponent = point - 1;
        if (code == 'g') {
            scientific = exponent < -4 || exponent >= precision;
            if (!f->alt) {
                while (len > 1 && digits[len - 1] == '0')
                    len--;
                precision = len;
            }
            precision -= scientific ? 1 : point;
            if (precision < 0)
                precision = 0;
        }
        if (scientific)
            point = 1;
    }
    int tail = 0;
    if (hex || scientific) {
        int v = exponent < 0 ? -exponent : exponent;
        do {
            suffix[tail++] = '0' + v % 10;
            v /= 10;
        } while (v);
        if (!hex && tail < 2)
            suffix[tail++] = '0';
        suffix[tail++] = exponent < 0 ? '-' : '+';
        suffix[tail++] = hex ? (upper ? 'P' : 'p') : (upper ? 'E' : 'e');
    }
    int dot = precision || f->alt;
    long padding = width - 2 * hex - (point > 0 ? point : 1) - dot - precision - tail;
    if (!f->left && !f->zero)
        repeat(p, ' ', padding);
    if (prefix)
        add(p, prefix);
    if (hex) {
        add(p, '0');
        add(p, upper ? 'X' : 'x');
    }
    if (!f->left && f->zero)
        repeat(p, '0', padding);
    if (point > 0)
        slice_digits(p, digits, len, 0, point);
    else
        add(p, '0');
    if (dot)
        add(p, '.');
    slice_digits(p, digits, len, point, precision);
    while (tail)
        add(p, suffix[--tail]);
    if (f->left)
        repeat(p, ' ', padding);
}

static int encoding_error(Output *p) {
    if (p->stream)
        flush(p);
    errno = EILSEQ;
    return -1;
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
        Format f = {0};
        for (;; s++) {
            if (*s == '-')
                f.left = 1;
            else if (*s == '+')
                f.plus = 1;
            else if (*s == ' ')
                f.space = 1;
            else if (*s == '0')
                f.zero = 1;
            else if (*s == '#')
                f.alt = 1;
            else
                break;
        }
        int width, precision = -1;
        if (*s == '*') {
            s++;
            width = va_arg(ap, int);
            if (width == INT_MIN)
                return -1;
            if (width < 0) {
                f.left = 1;
                width = -width;
            }
        } else {
            width = decimal(&s);
            if (width < 0)
                return -1;
        }
        int left = f.left;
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
        int length = 0, wide = *s == 'l';
        if (*s == 'L') {
            length = 3;
            s++;
        } else if (*s == 'h') {
            length = -1;
            s++;
            if (*s == 'h') {
                length = -2;
                s++;
            }
        } else if (*s == 'z' || *s == 'j' || *s == 't') {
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
        wide = wide && length == 1;
        if (!code)
            return -1;
        if (strchr("efgEFGaA", code)) {
            if (length != 0 && length != 1 && length != 3)
                return -1;
            f.width = width;
            f.precision = precision;
            print_real(p, &f, code, length == 3, ap);
        } else if (code == 's' && (!length || wide)) {
            const char *t = wide ? NULL : va_arg(ap, const char *);
            const wchar_t *w = wide ? va_arg(ap, const wchar_t *) : NULL;
            // Precision limits output bytes, one per character in the C
            // locale. Never inspect a code unit beyond the precision.
            long n = 0;
            while ((precision < 0 || n < precision) && (wide ? w[n] : t[n])) {
                if (wide && wctob(w[n]) == EOF)
                    return encoding_error(p);
                n++;
            }
            if (!left)
                repeat(p, ' ', width - n);
            for (long i = 0; i < n; i++)
                add(p, wide ? (char)w[i] : t[i]);
            if (left)
                repeat(p, ' ', width - n);
        } else if (code == 'c' && (!length || wide)) {
            int c = wide ? wctob(va_arg(ap, wint_t)) : va_arg(ap, int);
            if (wide && c == EOF)
                return encoding_error(p);
            if (!left)
                repeat(p, ' ', width - 1);
            add(p, c);
            if (left)
                repeat(p, ' ', width - 1);
        } else if (code == 'n') {
            if (length == 3 || width || precision >= 0 || left || f.plus || f.zero || f.space ||
                f.alt)
                return -1;
            if (length == -2)
                *va_arg(ap, signed char *) = p->count;
            else if (length == -1)
                *va_arg(ap, short *) = p->count;
            else if (length == 1)
                *va_arg(ap, long *) = p->count;
            else if (length == 2)
                *va_arg(ap, long long *) = p->count;
            else
                *va_arg(ap, int *) = p->count;
        } else {
            if (length == 3)
                return -1;
            int sign = 0, base = 10;
            unsigned long v;
            if (code == 'i' || code == 'd') {
                long x = length == 2   ? va_arg(ap, long long)
                         : length == 1 ? va_arg(ap, long)
                                       : va_arg(ap, int);
                if (length == -1)
                    x = (short)x;
                if (length == -2)
                    x = (signed char)x;
                sign = x < 0 ? '-' : f.plus ? '+' : f.space ? ' ' : 0;
                v = x < 0 ? 0UL - (unsigned long)x : (unsigned long)x;
            } else if (code == 'u' || code == 'x' || code == 'X' || code == 'o') {
                base = code == 'u' ? 10 : code == 'o' ? 8 : 16;
                v = length == 2   ? va_arg(ap, unsigned long long)
                    : length == 1 ? va_arg(ap, unsigned long)
                    : length < 0  ? (unsigned)va_arg(ap, int)
                                  : va_arg(ap, unsigned int);
                if (length == -1)
                    v = (unsigned short)v;
                if (length == -2)
                    v = (unsigned char)v;
            } else if (code == 'p' && !length) {
                base = 16;
                v = (unsigned long)va_arg(ap, void *);
            } else
                return -1;
            int prefix = code == 'p' || (base == 16 && f.alt && v);
            char digits[32];
            int n = 0;
            const char *alphabet = code == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            if (v || precision != 0 || code == 'p') {
                do {
                    digits[n++] = alphabet[v % base];
                    v /= base;
                } while (v);
            }
            int actual = precision > n ? precision : n;
            if (f.alt && base == 8 && actual == n && (!n || digits[n - 1] != '0'))
                actual++;
            long padding = (long)width - (sign != 0) - 2 * prefix - actual;
            int zero = f.zero && precision < 0 && !left;
            if (!left && !zero)
                repeat(p, ' ', padding);
            if (sign)
                add(p, sign);
            if (prefix) {
                add(p, '0');
                add(p, code == 'X' ? 'X' : 'x');
            }
            if (zero)
                repeat(p, '0', padding);
            repeat(p, '0', actual - n);
            while (n)
                add(p, digits[--n]);
            if (left)
                repeat(p, ' ', padding);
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

int vsprintf(char *dst, const char *fmt, va_list ap) {
    return vsnprintf(dst, (size_t)-1, fmt, ap);
}
int sprintf(char *dst, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vsprintf(dst, fmt, ap);
    va_end(ap);
    return result;
}
int vprintf(const char *fmt, va_list ap) {
    return vfprintf(stdout, fmt, ap);
}
