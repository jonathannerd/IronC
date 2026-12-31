#include <errno.h>
#include <math.h>

int main(void) {
    volatile double x = -0.0;
    if (!signbit(sinh(x)) || !signbit(tanh(x)) || !signbit(asinh(x)) || !signbit(atanh(x)) ||
        !signbit(expm1(x)) || !signbit(log1p(x)) || cosh(x) != 1)
        return 1;
    x = 0x1p-1074;
    if (sinh(x) != x || tanh(x) != x || asinh(x) != x || atanh(x) != x || expm1(x) != x ||
        log1p(x) != x || cosh(x) != 1)
        return 2;
    x = -INFINITY;
    if (sinh(x) != x || cosh(x) != -x || tanh(x) != -1 || asinh(x) != x || expm1(x) != -1)
        return 3;
    x = NAN;
    if (!isnan(sinh(x)) || !isnan(cosh(x)) || !isnan(tanh(x)) || !isnan(asinh(x)) ||
        !isnan(acosh(x)) || !isnan(atanh(x)) || !isnan(expm1(x)) || !isnan(log1p(x)))
        return 4;
    x = 0x1.633ce8fb9f87dp+9;
    errno = 0;
    if (!isfinite(cosh(x)) || !isfinite(sinh(-x)) || tanh(x) != 1 || errno)
        return 5;
#ifdef TEST_ERRNO
    x = 0x1.633ce8fb9f87ep+9;
    if (sinh(-x) != -INFINITY || errno != ERANGE)
        return 6;
    errno = 0;
    if (cosh(x) != INFINITY || errno != ERANGE)
        return 7;
    errno = 0;
    if (atanh(-1) != -INFINITY || errno != ERANGE)
        return 8;
    errno = 0;
    if (!isnan(atanh(2)) || errno != EDOM)
        return 9;
    errno = 0;
    if (!isnan(acosh(0.5)) || errno != EDOM)
        return 10;
    errno = 0;
    if (log1p(-1) != -INFINITY || errno != ERANGE)
        return 11;
    errno = 0;
    if (!isnan(log1p(-2)) || errno != EDOM)
        return 12;
#endif
    return 0;
}
