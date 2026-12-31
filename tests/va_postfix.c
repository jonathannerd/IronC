#include <stdarg.h>

typedef struct {
    double rate;
    long key;
} Item;
typedef struct {
    int data[6];
} Block;

int consume(int n, ...);
#ifndef CALLER_ONLY
int consume(int n, ...) {
    va_list ap;
    va_start(ap, n);
    long key = va_arg(ap, Item).key;
    double rate = va_arg(ap, Item *)->rate;
    int called = va_arg(ap, int (*)(int))(n);
    int element = va_arg(ap, int (*)[n])[1][n - 1];
    int total = 0;
    for (int i = 0; i < 10; i++) {
        total += va_arg(ap, int);
        rate += va_arg(ap, double);
    }
    // Both register classes are exhausted. The member expression now
    // addresses a temporary populated from the overflow area.
    key += va_arg(ap, Item).key;
    int fifth = va_arg(ap, Block).data[4];
    int last = va_arg(ap, int (*)(int))(called);
    int next = va_arg(ap, int (*)[n])[0][n - 1];
    va_end(ap);
    if (key != 42 || rate != 46.5 || total != 55)
        return 1;
    if (called != 2 * n + 1 || last != 4 * n + 3)
        return 2;
    if (fifth != 1234)
        return 3;
    return element == n + 100 && next == n ? 0 : 4;
}
#endif
#ifndef CALLEE_ONLY
static int twice(int n) {
    return 2 * n + 1;
}
int main(void) {
    Item a = {1.5, 13}, b = {2.75, 29};
    Block record = {{-1, 0, 2, 3, 1234, 5}};
    for (int n = 2; n < 26; n++) {
        int rows[2][n];
        rows[0][n - 1] = n;
        rows[1][n - 1] = n + 100;
        int result = consume(n, a, &a, twice, rows, 1, 0., 2, 1., 3, 2., 4, 3., 5, 4., 6, 5., 7, 6.,
                             8, 7., 9, 8., 10, 9., b, record, twice, rows);
        if (result)
            return result;
    }
    return 0;
}
#endif
