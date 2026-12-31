// The stored object is a real or integer scalar. Each compound operation
// uses complex arithmetic, then converts back to the declared object type.
#include <complex.h>
#include <stdatomic.h>

static _Atomic double number = 24;
static int addresses, operands;
static _Atomic double *address(void) {
    addresses++;
    return &number;
}
static double complex value(void) {
    operands++;
    return 18.0 + 7.0 * I;
}

int main(void) {
    if ((*address() += value()) != 42 || number != 42 || addresses != 1 || operands != 1)
        return 1;
    if ((number *= 0.5 + 1.5 * I) != 21 || number != 21)
        return 2;
    if ((number /= 1.0 + I) != 10.5 || number != 10.5)
        return 3;
    _Atomic float f = 2;
    if ((f -= 3.25L + 2.0L * I) != -1.25f || f != -1.25f)
        return 4;
    _Atomic int n = -23;
    if ((n /= 1.0 + I) != -11 || n != -11)
        return 5;
    if ((n += 0.75 + 3.0 * I) != -10 || n != -10)
        return 6;
    _Atomic _Bool b = 0;
    if (!(b += I) || !b)
        return 7;
    if ((b *= 0.0 + 0.0 * I) || b)
        return 8;
    return 0;
}
