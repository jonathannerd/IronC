#include <limits.h>

static volatile int calls;
static long read_once(long x) {
    calls++;
    return x;
}

static int check(long x) {
    if (x / -8 != -(x / 8) || x % -8 != x % 8)
        return 1;
    if (x / LONG_MIN != (x == LONG_MIN) || x % LONG_MIN != (x == LONG_MIN ? 0 : x))
        return 2;
    if (x / (1L << 32) * (1L << 32) + x % (1L << 32) != x)
        return 3;
    return 0;
}

int main(void) {
    if (check(LONG_MIN) || check(LONG_MIN + 1) || check(LONG_MAX) || check(-1) || check(0))
        return 1;
    if (read_once(-9) / 8 != -1 || read_once(-9) % -8 != -1 || read_once(9) / -8 != -1)
        return 2;
    if (read_once(-3) % -1 != 0 || read_once(2) / -1 != -2 || calls != 5)
        return 3;
    volatile int x = INT_MIN;
    if (x / INT_MIN != 1 || x % INT_MIN != 0 || x / -2 != 1073741824 || x % -2 != 0)
        return 4;
    x++;
    if (x / INT_MIN != 0 || x % INT_MIN != INT_MIN + 1 || x / 2 != -1073741823 || x % 2 != -1)
        return 5;
    return 0;
}
