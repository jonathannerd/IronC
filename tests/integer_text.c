#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdlib.h>
#include <wchar.h>

int main(void) {
    char *p;
    wchar_t *w;
    if (strtoll("  -9223372036854775808!", &p, 10) != LLONG_MIN || *p != '!')
        return 1;
    if (strtoull("0xFFFFffffFFFFffff_", &p, 0) != ULLONG_MAX || *p != '_')
        return 2;
    if (wcstoll(L"-0x2a\u03bb", &w, 16) != -42 || *w != 0x3bb)
        return 3;
    if (wcstoull(L"-0777?", &w, 0) != 0ULL - 511 || *w != '?')
        return 4;
    if (wcstoimax(L"  +zZ3 ", &w, 36) != 46623 || *w != ' ')
        return 5;
    errno = 0;
    if (strtoumax("18446744073709551616000z", &p, 10) != UINTMAX_MAX || *p != 'z' ||
        errno != ERANGE)
        return 6;
    errno = 0;
    if (wcstoumax(L"18446744073709551615", &w, 10) != UINTMAX_MAX || *w || errno)
        return 7;
    if (atol("-42") != -42 || atoll("+4294967296") != 4294967296LL || atof("0.625") != 0.625)
        return 8;
    if (llabs(-4294967296LL) != 4294967296LL || imaxabs(-42) != 42)
        return 9;
    div_t d = div(-17, 5);
    ldiv_t l = ldiv(17, -5);
    lldiv_t ll = lldiv(-4294967297LL, 2);
    imaxdiv_t m = imaxdiv(-4294967297L, -2);
    if (d.quot != -3 || d.rem != -2 || l.quot != -3 || l.rem != 2)
        return 10;
    if (ll.quot != -2147483648LL || ll.rem != -1 || m.quot != 2147483648L || m.rem != -1)
        return 11;
    const char *bad = "  -abc";
    if (strtoimax(bad, &p, 10) || p != bad)
        return 12;
    return 0;
}
