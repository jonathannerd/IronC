#include <stdarg.h>
static int sum(int n, ...) {
    va_list args;
    va_start(args, n);
    int total = 0;
    for (int i = 0; i < n; ++i) total += va_arg(args, int);
    va_end(args);
    return total;
}
int main(void) { return sum(8, 1, 2, 3, 4, 5, 6, 7, 8); }
