#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <math.h>

static int check(char *dst, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsprintf(dst, fmt, ap);
    va_end(ap);
    return n;
}
static int output(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vprintf(fmt, ap);
    va_end(ap);
    return n;
}
int main(void) {
    char buf[128];
    int n = snprintf(buf, sizeof buf, "%08x:%03d:%lld:%zu:%.*s:%c:%%", 0xdead, -3, LLONG_MIN,
                     sizeof buf, 3, "abcdef", 65);
    if (strcmp(buf, "0000dead:-03:-9223372036854775808:128:abc:A:%") || n != (int)strlen(buf))
        return 1;
    if (snprintf(NULL, 0, "hello %s", "there") != 11)
        return 2;
    if (snprintf(buf, 4, "%lu", 123456UL) != 6 || strcmp(buf, "123"))
        return 3;
    if (strcspn("hello", "lo") != 2 || strspn("hello", "eh") != 2 || !memchr(buf, '3', 3))
        return 4;
    if (fabs(-3.5) != 3.5 || !strstr("checker", "heck"))
        return 5;
    if (printf("%u %04X %.4s %d\n", UINT_MAX, 0xab, "test!", -19) != 25)
        return 6;
    if (snprintf(buf, sizeof buf, "%+012.4f/%#.5g/%0.0f", -1.5, 0.125, 2.5) != 22 ||
        strcmp(buf, "-000001.5000/0.12500/2"))
        return 7;
    if (snprintf(buf, sizeof buf, "%.20Lg", 1.0L + 0x1p-63L) != 21 ||
        strcmp(buf, "1.0000000000000000001"))
        return 8;
    if (sprintf(buf, "%d/%s/%.3f", -1, "ok", 2.5) != 11 || strcmp(buf, "-1/ok/2.500"))
        return 9;
    if (check(buf, "%02d:%02d", 0, 59) != 5 || strcmp(buf, "00:59") || output("%.0s", "x"))
        return 10;
    return 0;
}
