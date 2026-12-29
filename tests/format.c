#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <math.h>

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
    return 0;
}
