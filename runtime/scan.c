// C-locale formatted input. A one-byte lookahead suffices even
// for non-seekable streams. Leave the first unmatched byte for the caller.
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "format_cursor.h"

enum { EMPTY = -2, BYTE = -2, SHORT = -1, LONG = 1, LLONG = 2, EXTENDED = 3 };
typedef struct {
    FILE *file;
    const unsigned char *text;
    const wchar_t *wide;
    int look, wide_file;
    size_t count, left;
} Input;

static int peek(Input *in) {
    if (!in->left)
        return EOF;
    if (in->look == EMPTY) {
        if (in->wide_file) {
            wint_t c = fgetwc(in->file);
            in->look = c == WEOF ? EOF : (int)c;
        } else if (in->file)
            in->look = fgetc(in->file);
        else {
            int c = in->wide ? in->wide[in->count] : in->text[in->count];
            in->look = c > 0 ? c : EOF;
        }
    }
    return in->look;
}
static int take(Input *in) {
    int c = peek(in);
    if (c != EOF) {
        in->look = EMPTY;
        in->count++;
        in->left--;
    }
    return c;
}
// Keep every call to a narrow ctype function in its input domain.
// The C locale has no non-ASCII digits or whitespace.
static int ascii(int c) {
    return (unsigned)c < 128 ? c : EOF;
}
static void space(Input *in) {
    while (isspace(ascii(peek(in))))
        take(in);
}

static void store(va_list ap, int length, int uns, unsigned long value) {
    if (uns) {
        if (length == BYTE)
            *va_arg(ap, unsigned char *) = value;
        else if (length == SHORT)
            *va_arg(ap, unsigned short *) = value;
        else if (length == LONG)
            *va_arg(ap, unsigned long *) = value;
        else if (length == LLONG)
            *va_arg(ap, unsigned long long *) = value;
        else
            *va_arg(ap, unsigned *) = value;
    } else {
        if (length == BYTE)
            *va_arg(ap, signed char *) = value;
        else if (length == SHORT)
            *va_arg(ap, short *) = value;
        else if (length == LONG)
            *va_arg(ap, long *) = value;
        else if (length == LLONG)
            *va_arg(ap, long long *) = value;
        else
            *va_arg(ap, int *) = value;
    }
}

static int integer(Input *in, int spec, unsigned long *result) {
    int base = spec == 'i' ? 0 : spec == 'o' ? 8 : spec == 'd' || spec == 'u' ? 10 : 16;
    int negative = peek(in) == '-';
    if (negative || peek(in) == '+')
        take(in);
    int digits = 0;
    if ((!base || base == 16) && peek(in) == '0') {
        take(in);
        if (tolower(ascii(peek(in))) == 'x') {
            base = 16;
            take(in);
        } else {
            digits = 1;
            if (!base)
                base = 8;
        }
    }
    if (!base)
        base = 10;
    unsigned long value = 0;
    while (isxdigit(ascii(peek(in)))) {
        int c = peek(in);
        int d = isdigit(ascii(c)) ? c - '0' : tolower(ascii(c)) - 'a' + 10;
        if (d >= base)
            break;
        take(in);
        digits = 1;
        value = value * base + d;
    }
    *result = negative ? 0UL - value : value;
    return digits;
}

// Keep the entire input item for conversion at its requested precision.
// Initial subsequences such as "12e+" consume their prefix and fail.
// A broader character class would incorrectly swallow the 'f' in "12ft".
typedef struct {
    char local[96], *data;
    size_t count, capacity;
} Field;

static int append(Field *field, int c) {
    if (field->count == field->capacity) {
        if (field->capacity > (size_t)-1 / 2)
            return 0;
        char *larger = malloc(field->capacity * 2);
        if (!larger)
            return 0;
        memcpy(larger, field->data, field->count);
        if (field->data != field->local)
            free(field->data);
        field->data = larger;
        field->capacity *= 2;
    }
    field->data[field->count++] = c;
    return 1;
}
static int word(Input *in, Field *field, const char *tail) {
    while (*tail) {
        if (tolower(ascii(peek(in))) != *tail++ || !append(field, take(in)))
            return 0;
    }
    return 1;
}
static int real_item(Input *in, Field *field) {
    if ((peek(in) == '+' || peek(in) == '-') && !append(field, take(in)))
        return 0;
    if (tolower(ascii(peek(in))) == 'i') {
        if (!word(in, field, "inf"))
            return 0;
        return tolower(ascii(peek(in))) != 'i' || word(in, field, "inity");
    }
    if (tolower(ascii(peek(in))) == 'n') {
        if (!word(in, field, "nan"))
            return 0;
        if (peek(in) != '(')
            return 1;
        if (!append(field, take(in)))
            return 0;
        while (isalnum(ascii(peek(in))) || peek(in) == '_')
            if (!append(field, take(in)))
                return 0;
        return peek(in) == ')' && append(field, take(in));
    }
    int hex = 0, digits = 0, point = 0;
    if (peek(in) == '0') {
        if (!append(field, take(in)))
            return 0;
        digits = 1;
        if (tolower(ascii(peek(in))) == 'x') {
            if (!append(field, take(in)))
                return 0;
            digits = 0;
            hex = 1;
        }
    }
    for (;;) {
        int c = peek(in);
        if (c == '.' && !point)
            point = 1;
        else if (hex ? isxdigit(ascii(c)) : isdigit(ascii(c)))
            digits = 1;
        else
            break;
        if (!append(field, take(in)))
            return 0;
    }
    if (!digits)
        return 0;
    if (tolower(ascii(peek(in))) == (hex ? 'p' : 'e')) {
        if (!append(field, take(in)))
            return 0;
        if ((peek(in) == '+' || peek(in) == '-') && !append(field, take(in)))
            return 0;
        if (!isdigit(ascii(peek(in))))
            return 0;
        while (isdigit(ascii(peek(in))))
            if (!append(field, take(in)))
                return 0;
    }
    return 1;
}
static int real(Input *in, int length, int skip, va_list ap) {
    Field field = {0};
    field.data = field.local;
    field.capacity = sizeof field.local;
    int ok = real_item(in, &field) && append(&field, 0);
    if (ok && !skip) {
        if (length == EXTENDED)
            *va_arg(ap, long double *) = strtold(field.data, NULL);
        else if (length == LONG)
            *va_arg(ap, double *) = strtod(field.data, NULL);
        else
            *va_arg(ap, float *) = strtof(field.data, NULL);
    }
    if (field.data != field.local)
        free(field.data);
    return ok;
}

typedef struct {
    unsigned char table[256];
    Cursor ranges;
    int invert;
} ScanSet;
static int range_end(Cursor *fmt, int first) {
    if (fmt_peek(fmt) == '-') {
        Cursor next = *fmt;
        fmt_take(&next);
        int last = fmt_peek(&next);
        if (last && last != ']' && first <= last) {
            fmt_take(&next);
            *fmt = next;
            return last;
        }
    }
    return first;
}
// Cache the byte domain. Larger code points are tested against the
// ranges in the format string, without expanding arbitrarily large ranges.
static int scanset(Cursor *fmt, ScanSet *set) {
    set->invert = fmt_peek(fmt) == '^';
    if (set->invert)
        fmt_take(fmt);
    memset(set->table, set->invert, sizeof set->table);
    if (fmt_peek(fmt) == ']')
        set->table[fmt_take(fmt)] = !set->invert;
    set->ranges = *fmt;
    while (fmt_peek(fmt) && fmt_peek(fmt) != ']') {
        int first = fmt_take(fmt);
        if (first < 0)
            return 0;
        int last = range_end(fmt, first);
        for (int j = first; j <= last && j < 256; j++)
            set->table[j] = !set->invert;
    }
    return fmt_take(fmt) == ']';
}
static int contains(ScanSet *set, int c) {
    if ((unsigned)c < 256)
        return set->table[c];
    Cursor fmt = set->ranges;
    while (fmt_peek(&fmt) != ']') {
        int first = fmt_take(&fmt);
        int last = range_end(&fmt, first);
        if (c >= first && c <= last)
            return !set->invert;
    }
    return set->invert;
}

static int scan(Input *in, Cursor fmt, va_list ap) {
    int assignments = 0, completed = 0;
    while (fmt_peek(&fmt)) {
        in->left = (size_t)-1;
        int literal = fmt_take(&fmt);
        if (isspace(ascii(literal))) {
            space(in);
            continue;
        }
        if (literal != '%' || fmt_peek(&fmt) == '%') {
            if (literal == '%')
                fmt_take(&fmt);
            if (peek(in) == EOF)
                return completed ? assignments : EOF;
            if (peek(in) != literal)
                break;
            take(in);
            continue;
        }
        int skip = fmt_peek(&fmt) == '*';
        if (skip)
            fmt_take(&fmt);
        int width = 0;
        while (isdigit(ascii(fmt_peek(&fmt)))) {
            int d = fmt_take(&fmt) - '0';
            if (width > (INT_MAX - d) / 10)
                return assignments;
            width = 10 * width + d;
        }
        int c = fmt_peek(&fmt);
        int length = 0, wide = c == 'l';
        if (c == 'h' || c == 'l') {
            fmt_take(&fmt);
            length = c == 'h' ? SHORT : LONG;
            if (fmt_peek(&fmt) == c) {
                fmt_take(&fmt);
                length *= 2;
            }
        } else if (c == 'j' || c == 't' || c == 'z') {
            length = LONG;
            fmt_take(&fmt);
        } else if (c == 'L') {
            length = EXTENDED;
            fmt_take(&fmt);
        }
        int spec = fmt_take(&fmt);
        if (spec <= 0 || spec > 127)
            break;
        if (spec == 'n') {
            if (!skip && length != EXTENDED)
                store(ap, length, 0, in->count);
            completed = 1;
            continue;
        }
        if (spec != 'c' && spec != '[')
            space(in);
        if (peek(in) == EOF)
            return completed ? assignments : EOF;
        if (width)
            in->left = width;
        if (spec == 's' || spec == 'c' || spec == '[') {
            ScanSet set;
            if (length && !(wide && length == LONG))
                break;
            if (spec == '[' && !scanset(&fmt, &set))
                break;
            if (spec == 'c' && !width)
                in->left = 1;
            char *dst = skip || wide ? NULL : va_arg(ap, char *);
            wchar_t *wdst = skip || !wide ? NULL : va_arg(ap, wchar_t *);
            size_t n = 0;
            for (;;) {
                int c = peek(in);
                if (c == EOF || (spec == 's' && isspace(ascii(c))) ||
                    (spec == '[' && !contains(&set, c)))
                    break;
                if (wide) {
                    wint_t wc = fmt.wide ? (wint_t)c : btowc(c);
                    if (wc == WEOF) {
                        errno = EILSEQ;
                        return completed ? assignments : EOF;
                    }
                    if (wdst)
                        wdst[n] = wc;
                }
                if (dst) {
                    int byte = fmt.wide ? wctob(c) : c;
                    if (byte == EOF) {
                        errno = EILSEQ;
                        return completed ? assignments : EOF;
                    }
                    dst[n] = byte;
                }
                n++;
                take(in);
            }
            if (spec == 'c' && in->left)
                return completed ? assignments : EOF;
            if (!n)
                break;
            if (dst && spec != 'c')
                dst[n] = 0;
            if (wdst && spec != 'c')
                wdst[n] = 0;
        } else if (strchr("aAeEfFgG", spec) && (!length || length == LONG || length == EXTENDED)) {
            if (!real(in, length, skip, ap))
                break;
        } else if (strchr("diouxXp", spec) && length != EXTENDED) {
            unsigned long value;
            if (!integer(in, spec, &value))
                break;
            if (!skip) {
                if (spec == 'p')
                    *va_arg(ap, void **) = (void *)value;
                else
                    store(ap, length, spec != 'd' && spec != 'i', value);
            }
        } else
            break;
        completed = 1;
        assignments += !skip;
    }
    return assignments;
}

int vsscanf(const char *text, const char *fmt, va_list ap) {
    Input in = {.text = (const unsigned char *)text, .look = EMPTY};
    return scan(&in, (Cursor){fmt, NULL}, ap);
}
int vswscanf(const wchar_t *text, const wchar_t *fmt, va_list ap) {
    Input in = {.wide = text, .look = EMPTY};
    return scan(&in, (Cursor){NULL, fmt}, ap);
}
int swscanf(const wchar_t *text, const wchar_t *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vswscanf(text, fmt, ap);
    va_end(ap);
    return n;
}
static int file_scan(FILE *file, Cursor fmt, va_list ap) {
    int direction = fmt.wide ? 1 : -1;
    if (fwide(file, direction) != direction)
        return EOF;
    Input in = {.file = file, .look = EMPTY, .wide_file = fmt.wide != NULL};
    int result = scan(&in, fmt, ap);
    if (in.look >= 0) {
        if (in.wide_file)
            ungetwc(in.look, file);
        else
            ungetc(in.look, file);
    }
    return result;
}
int vfwscanf(FILE *file, const wchar_t *fmt, va_list ap) {
    return file_scan(file, (Cursor){NULL, fmt}, ap);
}
int fwscanf(FILE *file, const wchar_t *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vfwscanf(file, fmt, ap);
    va_end(ap);
    return n;
}
int vwscanf(const wchar_t *fmt, va_list ap) {
    return vfwscanf(stdin, fmt, ap);
}
int wscanf(const wchar_t *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vwscanf(fmt, ap);
    va_end(ap);
    return n;
}
int vfscanf(FILE *file, const char *fmt, va_list ap) {
    return file_scan(file, (Cursor){fmt, NULL}, ap);
}
int vscanf(const char *fmt, va_list ap) {
    return vfscanf(stdin, fmt, ap);
}
int sscanf(const char *text, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsscanf(text, fmt, ap);
    va_end(ap);
    return n;
}
int fscanf(FILE *file, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vfscanf(file, fmt, ap);
    va_end(ap);
    return n;
}
int scanf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vscanf(fmt, ap);
    va_end(ap);
    return n;
}
