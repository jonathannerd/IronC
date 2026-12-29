#include <time.h>
#include <locale.h>
#include <setjmp.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>

static jmp_buf outer, inner;
static volatile int depth;

static void escape(int n) {
    volatile long frame[12];
    frame[0] = n;
    if (n)
        escape(n - 1);
    depth = frame[0] + 1;
    longjmp(inner, 0);
}
static void nested(void) {
    switch (setjmp(inner)) {
    case 0:
        escape(32);
        break;
    case 1:
        longjmp(outer, -73);
        break;
    default:
        abort();
    }
}
int main(void) {
    volatile int changed = 0;
    switch (setjmp(outer)) {
    case 0:
        changed = 42;
        nested();
        return 1;
    case -73:
        break;
    default:
        return 2;
    }
    if (changed != 42 || depth != 1)
        return 3;
    time_t stamp;
    time_t now = time(&stamp);
    if (now <= 0 || stamp != now || clock() == (clock_t)-1 || difftime(stamp, now - 7) != 7)
        return 4;
    if (!setlocale(LC_ALL, "C") || strcmp(localeconv()->decimal_point, ".") ||
        strcoll("abc", "abd") >= 0 || !*strerror(ENOENT) || abs(-17) != 17 || labs(-45) != 45)
        return 5;
    return 0;
}
