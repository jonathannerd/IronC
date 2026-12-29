#include <math.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>

// x86-64 binary64. Preserve signed zero when splitting or scaling.
#define SIGN (1UL << 63)
#define EXP 0x7ff0000000000000UL
#define FRAC 0x000fffffffffffffUL
static uint64_t bits(double x) {
    uint64_t u;
    memcpy(&u, &x, 8);
    return u;
}
static double real(uint64_t u) {
    double x;
    memcpy(&x, &u, 8);
    return x;
}
static double domain(void) {
    errno = EDOM;
    return real(EXP | (1UL << 51));
}
double fabs(double x) {
    return real(bits(x) & ~SIGN);
}
double copysign(double x, double y) {
    return real((bits(x) & ~SIGN) | (bits(y) & SIGN));
}
double trunc(double x) {
    uint64_t u = bits(x);
    int exponent = (int)((u & EXP) >> 52) - 1023;
    if (exponent < 0)
        return real(u & SIGN);
    if (exponent >= 52)
        return x;
    return real(u & ~(FRAC >> exponent));
}
double floor(double x) {
    double i = trunc(x);
    return x < i ? i - 1 : i;
}
double ceil(double x) {
    double i = trunc(x);
    return x > i ? i + 1 : i;
}
double round(double x) {
    double i = trunc(x);
    if ((bits(x) & EXP) == EXP)
        return x;
    return fabs(x - i) >= 0.5 ? i + copysign(1, x) : i;
}
double modf(double x, double *i) {
    *i = trunc(x);
    if (x == *i)
        return copysign(0, x);
    return x - *i;
}
double frexp(double x, int *exp) {
    uint64_t u = bits(x);
    *exp = 0;
    if ((u & EXP) == EXP || !(u & ~SIGN))
        return x;
    if (!(u & EXP)) {
        u = bits(x * 0x1p54);
        *exp = -54;
    }
    *exp += (int)((u & EXP) >> 52) - 1022;
    return real((u & ~EXP) | (1022UL << 52));
}
double ldexp(double x, int power) {
    if (x == 0 || (bits(x) & EXP) == EXP)
        return x;
    int e;
    uint64_t u = bits(frexp(x, &e));
    long target = (long)e + power + 1022;
    if (target >= 2047) {
        errno = ERANGE;
        return real((u & SIGN) | EXP);
    }
    if (target > 0)
        return real((u & ~EXP) | ((uint64_t)target << 52));
    // Only the final multiplication can round, including at true minimum.
    double result = target < -52 ? copysign(0, x)
                                 : real((u & ~EXP) | ((uint64_t)(target + 54) << 52)) * 0x1p-54;
    if (!result)
        errno = ERANGE;
    return result;
}
double fmod(double x, double y) {
    if (x != x || y != y)
        return x + y;
    if (!y || (bits(x) & EXP) == EXP)
        return domain();
    double a = fabs(x), b = fabs(y);
    if (a < b)
        return x;
    int ea, eb;
    double r = frexp(a, &ea);
    double d = frexp(b, &eb);
    // Binary long division. A subtraction is exact because d <= r < 2d.
    for (int j = ea; j > eb; j--) {
        if (r >= d)
            r -= d;
        r += r;
    }
    if (r >= d)
        r -= d;
    return copysign(ldexp(r, eb), x);
}

// Reduce log to 2*atanh((m-1)/(m+1)), with |z| below 0.172.
static const long double ln2 = 0.693147180559945309417232121458176568L;
static long double logarithm(double x) {
    int e;
    long double m = frexp(x, &e);
    if (m < 0.70710678118654752440L) {
        m *= 2;
        e--;
    }
    long double z = (m - 1) / (m + 1), z2 = z * z, s = 0;
    for (int i = 29; i > 0; i -= 2)
        s = 1.0L / i + s * z2;
    return e * ln2 + 2 * z * s;
}
double log(double x) {
    if (x < 0)
        return domain();
    if (!x) {
        errno = ERANGE;
        return real(SIGN | EXP);
    }
    if ((bits(x) & EXP) == EXP)
        return x;
    return logarithm(x);
}
double log2(double x) {
    if (!(x > 0) || (bits(x) & EXP) == EXP)
        return log(x);
    return logarithm(x) / ln2;
}
double log10(double x) {
    if (!(x > 0) || (bits(x) & EXP) == EXP)
        return log(x);
    return logarithm(x) / 2.3025850929940456840179914546843642L;
}
static double exponential(long double x) {
    if (x > 710 || x < -746) {
        errno = ERANGE;
        return x > 0 ? real(EXP) : 0;
    }
    int k = (int)(x / ln2 + (x < 0 ? -0.5L : 0.5L));
    long double r = x - k * ln2, s = 1;
    for (int j = 18; j > 0; j--)
        s = 1 + s * r / j;
    return ldexp((double)s, k);
}
double exp(double x) {
    if ((bits(x) & EXP) == EXP)
        return x < 0 ? 0 : x;
    return exponential(x);
}
double pow(double x, double y) {
    if (!y || x == 1)
        return 1;
    if (x != x || y != y)
        return x + y;
    double a = fabs(x);
    if ((bits(y) & EXP) == EXP) {
        if (a == 1)
            return 1;
        return (a > 1) == (y > 0) ? real(EXP) : 0;
    }
    int integral = y == trunc(y);
    int odd = integral && fabs(y) < 0x1p53 && ((long)y & 1);
    int negative = (bits(x) & SIGN) && odd;
    if (!x || (bits(x) & EXP) == EXP) {
        if (!x && y < 0)
            errno = ERANGE;
        double v = (a > 1) == (y > 0) ? real(EXP) : 0;
        return negative ? -v : v;
    }
    if (x < 0 && !integral)
        return domain();
    if (a == 1)
        return negative ? -1 : 1;
    double answer;
    if (integral && fabs(y) <= 1024) {
        unsigned n = (unsigned)fabs(y);
        long double factor = y < 0 ? 1.0L / a : a, product = 1;
        while (n) {
            if (n & 1)
                product *= factor;
            n >>= 1;
            if (n)
                factor *= factor;
        }
        answer = (double)product;
        if (!answer || (bits(answer) & EXP) == EXP)
            errno = ERANGE;
    } else
        answer = exponential(y * logarithm(a));
    return negative ? -answer : answer;
}
