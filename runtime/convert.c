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
