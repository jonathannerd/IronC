#include <inttypes.h>
#include <wchar.h>
#include <wctype.h>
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

// The target has 64-bit long, long long and intmax_t. Keep the input
// width separate from the accumulator, and stop at the first non-ASCII
// code unit without trying to interpret it as a narrow character.
static int code_unit(const void *text, size_t pos, int wide) {
    if (!wide)
        return ((const unsigned char *)text)[pos];
    int c = ((const wchar_t *)text)[pos];
    return (unsigned)c < 128 ? c : 0;
}
static unsigned long parse_number(const void *text, size_t *read, int base, int uns, int wide) {
    size_t pos = 0;
    *read = 0;
    if (base < 0 || base == 1 || base > 36) {
        errno = EINVAL;
        return 0;
    }
    while (isspace(code_unit(text, pos, wide)))
        ++pos;
    int sign = code_unit(text, pos, wide);
    int neg = sign == '-';
    if (neg || sign == '+')
        ++pos;
    int zero = code_unit(text, pos, wide) == '0';
    if ((!base || base == 16) && zero && tolower(code_unit(text, pos + 1, wide)) == 'x' &&
        isxdigit(code_unit(text, pos + 2, wide))) {
        pos += 2;
        base = 16;
    }
    if (!base)
        base = zero ? 8 : 10;
    size_t digits = pos;
    unsigned long x = 0;
    unsigned long max = uns ? ULONG_MAX : (unsigned long)LONG_MAX + neg;
    unsigned long cutoff = max / base;
    int last = max % base;
    int overflow = 0;
    for (;;) {
        int c = code_unit(text, pos, wide);
        if (!isalnum(c))
            break;
        int d = isdigit(c) ? c - '0' : tolower(c) - 'a' + 10;
        if (d >= base)
            break;
        if (x > cutoff || (x == cutoff && d > last))
            overflow = 1;
        if (!overflow)
            x = x * base + d;
        ++pos;
    }
    if (pos != digits)
        *read = pos;
    if (overflow) {
        errno = ERANGE;
        return uns ? ULONG_MAX : neg ? (unsigned long)LONG_MIN : (unsigned long)LONG_MAX;
    }
    return neg ? 0UL - x : x;
}
static unsigned long parse_string(const char *s, char **end, int base, int uns) {
    size_t n;
    unsigned long v = parse_number(s, &n, base, uns, 0);
    if (end)
        *end = (char *)s + n;
    return v;
}
static unsigned long parse_wide(const wchar_t *s, wchar_t **end, int base, int uns) {
    size_t n;
    unsigned long v = parse_number(s, &n, base, uns, 1);
    if (end)
        *end = (wchar_t *)s + n;
    return v;
}
unsigned long strtoul(const char *s, char **end, int base) {
    return parse_string(s, end, base, 1);
}
long strtol(const char *s, char **end, int base) {
    return parse_string(s, end, base, 0);
}
long long strtoll(const char *s, char **end, int base) {
    return strtol(s, end, base);
}
unsigned long long strtoull(const char *s, char **end, int base) {
    return strtoul(s, end, base);
}
intmax_t strtoimax(const char *s, char **end, int base) {
    return strtol(s, end, base);
}
uintmax_t strtoumax(const char *s, char **end, int base) {
    return strtoul(s, end, base);
}
unsigned long wcstoul(const wchar_t *s, wchar_t **end, int base) {
    return parse_wide(s, end, base, 1);
}
long wcstol(const wchar_t *s, wchar_t **end, int base) {
    return parse_wide(s, end, base, 0);
}
long long wcstoll(const wchar_t *s, wchar_t **end, int base) {
    return wcstol(s, end, base);
}
unsigned long long wcstoull(const wchar_t *s, wchar_t **end, int base) {
    return wcstoul(s, end, base);
}
intmax_t wcstoimax(const wchar_t *s, wchar_t **end, int base) {
    return wcstol(s, end, base);
}
uintmax_t wcstoumax(const wchar_t *s, wchar_t **end, int base) {
    return wcstoul(s, end, base);
}
int atoi(const char *s) {
    return strtol(s, NULL, 10);
}
long atol(const char *s) {
    return strtol(s, NULL, 10);
}
long long atoll(const char *s) {
    return strtoll(s, NULL, 10);
}
double atof(const char *s) {
    return strtod(s, NULL);
}
int abs(int n) {
    return n < 0 ? -n : n;
}
long labs(long n) {
    return n < 0 ? -n : n;
}
long long llabs(long long n) {
    return n < 0 ? -n : n;
}
intmax_t imaxabs(intmax_t n) {
    return n < 0 ? -n : n;
}
div_t div(int x, int y) {
    div_t r = {x / y, x % y};
    return r;
}
ldiv_t ldiv(long x, long y) {
    ldiv_t r = {x / y, x % y};
    return r;
}
lldiv_t lldiv(long long x, long long y) {
    lldiv_t r = {x / y, x % y};
    return r;
}
imaxdiv_t imaxdiv(intmax_t x, intmax_t y) {
    imaxdiv_t r = {x / y, x % y};
    return r;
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
    case ENOSYS:
        return "Function not implemented";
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
    case EILSEQ:
        return "Invalid or incomplete multibyte or wide character";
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

int isblank(int c) {
    return c == ' ' || c == '\t';
}

// The C locale shares one ASCII classification table between narrow
// and wide entry points. Test range before narrowing, including WEOF.
#define WIDE_CLASS(name)                                                                           \
    int isw##name(wint_t c) {                                                                      \
        return (unsigned)c < 128 && is##name((int)c);                                              \
    }
WIDE_CLASS(alnum)
WIDE_CLASS(alpha)
WIDE_CLASS(blank)
WIDE_CLASS(cntrl)
WIDE_CLASS(digit)
WIDE_CLASS(graph)
WIDE_CLASS(lower)
WIDE_CLASS(print)
WIDE_CLASS(punct)
WIDE_CLASS(space)
WIDE_CLASS(upper)
WIDE_CLASS(xdigit)
#undef WIDE_CLASS

static const struct {
    const char *name;
    int (*test)(wint_t);
} classes[] = {{"alnum", iswalnum}, {"alpha", iswalpha}, {"blank", iswblank},
               {"cntrl", iswcntrl}, {"digit", iswdigit}, {"graph", iswgraph},
               {"lower", iswlower}, {"print", iswprint}, {"punct", iswpunct},
               {"space", iswspace}, {"upper", iswupper}, {"xdigit", iswxdigit}};

wctype_t wctype(const char *name) {
    for (size_t i = 0; i < sizeof classes / sizeof classes[0]; i++)
        if (!strcmp(name, classes[i].name))
            return i + 1;
    return 0;
}
int iswctype(wint_t c, wctype_t desc) {
    if (!desc || desc > sizeof classes / sizeof classes[0])
        return 0;
    return classes[desc - 1].test(c);
}
wint_t towlower(wint_t c) {
    return iswupper(c) ? c + 32 : c;
}
wint_t towupper(wint_t c) {
    return iswlower(c) ? c - 32 : c;
}

#ifdef __APPLE__
#define LOWER_DESC 1
#define UPPER_DESC 2
#else
static const int lower, upper;
#define LOWER_DESC (&lower)
#define UPPER_DESC (&upper)
#endif
wctrans_t wctrans(const char *name) {
    if (!strcmp(name, "tolower"))
        return LOWER_DESC;
    if (!strcmp(name, "toupper"))
        return UPPER_DESC;
    return 0;
}
wint_t towctrans(wint_t c, wctrans_t desc) {
    if (desc == LOWER_DESC)
        return towlower(c);
    if (desc == UPPER_DESC)
        return towupper(c);
    return c;
}
