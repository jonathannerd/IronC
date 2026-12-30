// Narrow C-locale formatted input. A one-byte lookahead suffices even
// for non-seekable streams. Leave the first unmatched byte for the caller.
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum { EMPTY = -2, BYTE = -2, SHORT = -1, LONG = 1, LLONG = 2, EXTENDED = 3 };
typedef struct {
    FILE *file;
    const unsigned char *text;
    int look;
    size_t count, left;
} Input;

static int peek(Input *in) {
    if (!in->left)
        return EOF;
    if (in->look == EMPTY) {
        if (in->file)
            in->look = fgetc(in->file);
        else {
            int c = in->text[in->count];
            in->look = c ? c : EOF;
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
static void space(Input *in) {
    while (isspace(peek(in)))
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
        if (tolower(peek(in)) == 'x') {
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
    while (isxdigit(peek(in))) {
        int c = peek(in);
        int d = isdigit(c) ? c - '0' : tolower(c) - 'a' + 10;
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
        if (tolower(peek(in)) != *tail++ || !append(field, take(in)))
            return 0;
    }
    return 1;
}
static int real_item(Input *in, Field *field) {
    if ((peek(in) == '+' || peek(in) == '-') && !append(field, take(in)))
        return 0;
    if (tolower(peek(in)) == 'i') {
        if (!word(in, field, "inf"))
            return 0;
        return tolower(peek(in)) != 'i' || word(in, field, "inity");
    }
    if (tolower(peek(in)) == 'n') {
        if (!word(in, field, "nan"))
            return 0;
        if (peek(in) != '(')
            return 1;
        if (!append(field, take(in)))
            return 0;
        while (isalnum(peek(in)) || peek(in) == '_')
            if (!append(field, take(in)))
                return 0;
        return peek(in) == ')' && append(field, take(in));
    }
    int hex = 0, digits = 0, point = 0;
    if (peek(in) == '0') {
        if (!append(field, take(in)))
            return 0;
        digits = 1;
        if (tolower(peek(in)) == 'x') {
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
        else if (hex ? isxdigit(c) : isdigit(c))
            digits = 1;
        else
            break;
        if (!append(field, take(in)))
            return 0;
    }
    if (!digits)
        return 0;
    if (tolower(peek(in)) == (hex ? 'p' : 'e')) {
        if (!append(field, take(in)))
            return 0;
        if ((peek(in) == '+' || peek(in) == '-') && !append(field, take(in)))
            return 0;
        if (!isdigit(peek(in)))
            return 0;
        while (isdigit(peek(in)))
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

static const char *scanset(const char *fmt, unsigned char *table) {
    int invert = *fmt == '^';
    fmt += invert;
    memset(table, invert, 256);
    if (*fmt == ']')
        table[(unsigned char)*fmt++] = !invert;
    while (*fmt && *fmt != ']') {
        int first = (unsigned char)*fmt++;
        int last = first;
        if (*fmt == '-' && fmt[1] && fmt[1] != ']' && first <= (unsigned char)fmt[1]) {
            last = (unsigned char)fmt[1];
            fmt += 2;
        }
        for (int j = first; j <= last; j++)
            table[j] = !invert;
    }
    return *fmt ? fmt + 1 : NULL;
}

static int scan(Input *in, const char *fmt, va_list ap) {
    int assignments = 0, completed = 0;
    while (*fmt) {
        in->left = (size_t)-1;
        if (isspace((unsigned char)*fmt)) {
            space(in);
            fmt++;
            continue;
        }
        if (*fmt != '%' || fmt[1] == '%') {
            if (*fmt == '%')
                fmt++;
            if (peek(in) == EOF)
                return completed ? assignments : EOF;
            if (peek(in) != (unsigned char)*fmt++)
                break;
            take(in);
            continue;
        }
        fmt++;
        int skip = *fmt == '*';
        fmt += skip;
        int width = 0;
        while (isdigit((unsigned char)*fmt)) {
            int d = *fmt++ - '0';
            if (width > (INT_MAX - d) / 10)
                return assignments;
            width = 10 * width + d;
        }
        int length = 0, wide = *fmt == 'l';
        if (*fmt == 'h' || *fmt == 'l') {
            int c = *fmt++;
            length = c == 'h' ? SHORT : LONG;
            if (*fmt == c) {
                fmt++;
                length *= 2;
            }
        } else if (*fmt == 'j' || *fmt == 't' || *fmt == 'z') {
            length = LONG;
            fmt++;
        } else if (*fmt == 'L') {
            length = EXTENDED;
            fmt++;
        }
        int spec = *fmt++;
        if (!spec)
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
            unsigned char table[256];
            if (length && !(wide && length == LONG))
                break;
            if (spec == '[') {
                fmt = scanset(fmt, table);
                if (!fmt)
                    break;
            }
            if (spec == 'c' && !width)
                in->left = 1;
            char *dst = skip || wide ? NULL : va_arg(ap, char *);
            wchar_t *wdst = skip || !wide ? NULL : va_arg(ap, wchar_t *);
            size_t n = 0;
            for (;;) {
                int c = peek(in);
                if (c == EOF || (spec == 's' && isspace(c)) || (spec == '[' && !table[c]))
                    break;
                if (wide) {
                    wint_t wc = btowc(c);
                    if (wc == WEOF) {
                        errno = EILSEQ;
                        return completed ? assignments : EOF;
                    }
                    if (wdst)
                        wdst[n] = wc;
                }
                if (dst)
                    dst[n] = c;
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
    Input in = {NULL, (const unsigned char *)text, EMPTY, 0, 0};
    return scan(&in, fmt, ap);
}
int vfscanf(FILE *file, const char *fmt, va_list ap) {
    Input in = {file, NULL, EMPTY, 0, 0};
    int result = scan(&in, fmt, ap);
    if (in.look >= 0)
        ungetc(in.look, file);
    return result;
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
