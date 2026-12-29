#include <stdint.h>
#include <locale.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <limits.h>
#include <errno.h>

// ASCII C locale, single-threaded runtime.
static int last_error;
int *__errno_location(void) {
    return &last_error;
}
int isdigit(int c) {
    return c >= '0' && c <= '9';
}
int islower(int c) {
    return c >= 'a' && c <= 'z';
}
int isupper(int c) {
    return c >= 'A' && c <= 'Z';
}
int isalpha(int c) {
    return islower(c) || isupper(c);
}
int isalnum(int c) {
    return isalpha(c) || isdigit(c);
}
int isspace(int c) {
    return c == ' ' || (c >= '\t' && c <= '\r');
}
int tolower(int c) {
    return isupper(c) ? c + 32 : c;
}
int toupper(int c) {
    return islower(c) ? c - 32 : c;
}
int isxdigit(int c) {
    return isdigit(c) || (tolower(c) >= 'a' && tolower(c) <= 'f');
}
int isprint(int c) {
    return c >= 32 && c < 127;
}
int isgraph(int c) {
    return c > 32 && c < 127;
}
int iscntrl(int c) {
    return (c >= 0 && c < 32) || c == 127;
}
int ispunct(int c) {
    return isgraph(c) && !isalnum(c);
}

static unsigned long parse_number(const char *text, char **end, int base, int uns) {
    const char *p = text;
    if (end)
        *end = (char *)text;
    if (base < 0 || base == 1 || base > 36) {
        errno = EINVAL;
        return 0;
    }
    while (isspace((unsigned char)*p))
        p++;
    int neg = *p == '-';
    if (neg || *p == '+')
        p++;
    if ((!base || base == 16) && *p == '0' && tolower(p[1]) == 'x' && isxdigit(p[2])) {
        p += 2;
        base = 16;
    }
    if (!base)
        base = *p == '0' ? 8 : 10;
    const char *digits = p;
    unsigned long x = 0;
    unsigned long max = uns ? ULONG_MAX : (unsigned long)LONG_MAX + neg;
    int overflow = 0;
    while (isalnum((unsigned char)*p)) {
        int d = isdigit(*p) ? *p - '0' : tolower(*p) - 'a' + 10;
        if (d >= base)
            break;
        if (x > (max - d) / base)
            overflow = 1;
        x = x * base + d;
        p++;
    }
    if (end && p != digits)
        *end = (char *)p;
    if (overflow) {
        errno = ERANGE;
        return uns ? ULONG_MAX : neg ? (unsigned long)LONG_MIN : (unsigned long)LONG_MAX;
    }
    return neg ? 0UL - x : x;
}
unsigned long strtoul(const char *s, char **end, int base) {
    return parse_number(s, end, base, 1);
}
long strtol(const char *s, char **end, int base) {
    return parse_number(s, end, base, 0);
}
int atoi(const char *s) {
    return strtol(s, NULL, 10);
}

int abs(int n) {
    return n < 0 ? -n : n;
}
long labs(long n) {
    return n < 0 ? -n : n;
}
int strcoll(const char *a, const char *b) {
    return strcmp(a, b);
}
struct lconv *localeconv(void) {
    static struct lconv c = {".", "", ""};
    return &c;
}
char *setlocale(int category, const char *name) {
    if (category < 0 || category > LC_ALL)
        return NULL;
    if (!name || !*name || !strcmp(name, "C") || !strcmp(name, "POSIX"))
        return "C";
    return NULL;
}
char *strerror(int n) {
    switch (n) {
    case 0:
        return "Success";
    case ENOENT:
        return "No such file or directory";
    case EINTR:
        return "Interrupted system call";
    case EAGAIN:
        return "Resource temporarily unavailable";
    case ENOMEM:
        return "Cannot allocate memory";
    case EINVAL:
        return "Invalid argument";
    case EDOM:
        return "Numerical argument out of domain";
    case ERANGE:
        return "Numerical result out of range";
    default:
        return "Unknown error";
    }
}

#include "../src/ratio.h"
static int prefix(const char *s, const char *name) {
    while (*name) {
        if (tolower((unsigned char)*s++) != *name++)
            return 0;
    }
    return 1;
}
static uint64_t read_real(const char *text, char **end, int single, int *se) {
    const char *p = text;
    if (end)
        *end = (char *)text;
    while (isspace((unsigned char)*p))
        p++;
    int negative = *p == '-';
    if (negative || *p == '+')
        p++;
    uint64_t u = 0;
    int range = 0, missing;
    int infinity = prefix(p, "inf"), nan = prefix(p, "nan");
    if (infinity) {
        p += 3;
        if (prefix(p, "inity"))
            p += 5;
    } else if (nan) {
        p += 3;
        if (*p == '(') {
            const char *q = p + 1;
            while (isalnum((unsigned char)*q) || *q == '_')
                q++;
            if (*q == ')')
                p = q + 1;
        }
    } else {
        const char *stop;
        u = parse_ratio(p, &stop, single, se, &range, &missing);
        if (stop == p)
            return 0;
        if (range)
            errno = ERANGE;
        p = stop;
    }
    if (end)
        *end = (char *)p;
    if (infinity || nan || range > 0) {
        if (se) {
            *se = 32767;
            u = nan ? 0xc000000000000000UL : 0x8000000000000000UL;
        } else if (single)
            u = nan ? 0x7fc00000UL : 0x7f800000UL;
        else
            u = nan ? 0x7ff8000000000000UL : 0x7ff0000000000000UL;
    }
    if (negative) {
        if (se)
            *se |= 32768;
        else
            u |= 1UL << (single ? 31 : 63);
    }
    return u;
}
double strtod(const char *s, char **end) {
    uint64_t bits = read_real(s, end, 0, NULL);
    double x;
    memcpy(&x, &bits, 8);
    return x;
}
float strtof(const char *s, char **end) {
    uint64_t bits = read_real(s, end, 1, NULL);
    float x;
    memcpy(&x, &bits, 4);
    return x;
}
long double strtold(const char *s, char **end) {
    int se = 0;
    uint64_t bits = read_real(s, end, 0, &se);
    long double x = 0;
    memcpy(&x, &bits, 8);
    memcpy((char *)&x + 8, &se, 2);
    return x;
}
