#include <math.h>
#include <complex.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <limits.h>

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
// Compare with the full direction before changing the source format. For
// example 1+2^-63 is larger than 1 in extended precision but rounds to 1
// in binary64. A match returns y, including its sign when both are zero.
static void step_range(int category) {
    if (category == FP_INFINITE || category == FP_SUBNORMAL || category == FP_ZERO)
        errno = ERANGE;
}
float nexttowardf(float x, long double y) {
    if (isnan(x) || isnan(y))
        return (float)(x + y);
    if (x == y)
        return (float)y;
    union {
        float f;
        uint32_t u;
    } a = {x};
    if (x == 0)
        a.u = (signbit(y) ? 0x80000000U : 0) | 1;
    else if ((x < y) == (x > 0))
        a.u++;
    else
        a.u--;
    step_range(fpclassify(a.f));
    return a.f;
}
double nexttoward(double x, long double y) {
    if (isnan(x) || isnan(y))
        return (double)(x + y);
    if (x == y)
        return (double)y;
    uint64_t u = bits(x);
    if (x == 0)
        u = (signbit(y) ? SIGN : 0) | 1;
    else if ((x < y) == (x > 0))
        u++;
    else
        u--;
    double z = real(u);
    step_range(fpclassify(z));
    return z;
}
float nextafterf(float x, float y) {
    return nexttowardf(x, y);
}
double nextafter(double x, double y) {
    return nexttoward(x, y);
}
#ifndef __LONG_DOUBLE_64__
typedef union {
    long double value;
    struct {
        uint64_t sig;
        uint16_t se;
    } parts;
} Extended;
#endif
long double nextafterl(long double x, long double y) {
#ifdef __LONG_DOUBLE_64__
    return nextafter(x, y);
#else
    if (isnan(x) || isnan(y))
        return x + y;
    if (x == y)
        return y;
    Extended a = {x};
    uint64_t sig = a.parts.sig;
    unsigned exp = a.parts.se & 0x7fff;
    unsigned sign = a.parts.se & 0x8000;
    // The x87 integer bit is explicit. Adjacent normal binades touch
    // at a full significand and 0x8000... in the next exponent.
    if (!x) {
        sign = signbit(y) ? 0x8000 : 0;
        sig = 1;
    } else if ((x < y) == (x > 0)) {
        if (++sig == 0) {
            sig = SIGN;
            exp++;
        } else if (exp == 0 && sig == SIGN)
            exp = 1;
    } else if (sig == SIGN) {
        exp--;
        sig = exp ? UINT64_MAX : SIGN - 1;
    } else
        sig--;
    a.parts.sig = sig;
    a.parts.se = sign | exp;
    step_range(fpclassify(a.value));
    return a.value;
#endif
}
long double nexttowardl(long double x, long double y) {
    return nextafterl(x, y);
}

float copysignf(float x, float y) {
    return signbit(x) == signbit(y) ? x : -x;
}
float fabsf(float x) {
    return copysignf(x, 0);
}
long double copysignl(long double x, long double y) {
    return signbit(x) == signbit(y) ? x : -x;
}
long double fabsl(long double x) {
    return copysignl(x, 0);
}

// Keep the subtraction in the requested precision, including on overflow.
// For opposite zeros use negative zero for the minimum and positive for
// the maximum. A single NaN does not displace a numeric operand.
#define REAL_DIFFERENCE(T, suffix)                                                                 \
    T fmin##suffix(T x, T y) {                                                                     \
        if (isnan(x))                                                                              \
            return y;                                                                              \
        if (isnan(y))                                                                              \
            return x;                                                                              \
        return x < y || (x == y && signbit(x)) ? x : y;                                            \
    }                                                                                              \
    T fmax##suffix(T x, T y) {                                                                     \
        if (isnan(x))                                                                              \
            return y;                                                                              \
        if (isnan(y))                                                                              \
            return x;                                                                              \
        return x > y || (x == y && !signbit(x)) ? x : y;                                           \
    }                                                                                              \
    T fdim##suffix(T x, T y) {                                                                     \
        if (isnan(x) || isnan(y))                                                                  \
            return x + y;                                                                          \
        if (x <= y)                                                                                \
            return 0;                                                                              \
        T z = x - y;                                                                               \
        if (isinf(z) && isfinite(x) && isfinite(y))                                                \
            errno = ERANGE;                                                                        \
        return z;                                                                                  \
    }
REAL_DIFFERENCE(float, f)
REAL_DIFFERENCE(double, )
REAL_DIFFERENCE(long double, l)
#undef REAL_DIFFERENCE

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

float frexpf(float x, int *exp) {
    return (float)frexp(x, exp);
}
long double frexpl(long double x, int *exp) {
#ifdef __LONG_DOUBLE_64__
    return frexp(x, exp);
#else
    *exp = 0;
    if (!x || !isfinite(x))
        return x;
    Extended a = {x};
    int e = (a.parts.se & 0x7fff) - 16382;
    if (e == -16382) {
        // Subnormals use the smallest normal exponent without its
        // integer bit. Normalize the significand using exact shifts.
        e++;
        while (!(a.parts.sig & SIGN)) {
            a.parts.sig <<= 1;
            e--;
        }
    }
    *exp = e;
    a.parts.se = (a.parts.se & 0x8000) | 16382;
    return a.value;
#endif
}
float ldexpf(float x, int power) {
    if (!x || !isfinite(x))
        return x;
    int e;
    frexpf(x, &e);
    if ((long)e + power > 128) {
        errno = ERANGE;
        return copysignf(INFINITY, x);
    }
    // The exact scaled value fits in binary64 throughout the binary32
    // rounding interval, including halfway to the least subnormal.
    float f = (float)ldexp(x, power);
    if (!f)
        errno = ERANGE;
    return f;
}
long double ldexpl(long double x, int power) {
#ifdef __LONG_DOUBLE_64__
    return ldexp(x, power);
#else
    if (!x || !isfinite(x))
        return x;
    int e;
    Extended a = {frexpl(x, &e)};
    long target = (long)e + power + 16382;
    if (target >= 32767) {
        errno = ERANGE;
        return copysignl(INFINITY, x);
    }
    if (target <= 0) {
        uint64_t u = a.parts.sig;
        long shift = 1 - target;
        // Round once to nearest, breaking ties to even. A shift by
        // exactly 64 can still round a value above halfway up to one.
        if (shift >= 64)
            u = shift == 64 && u > SIGN;
        else {
            uint64_t half = 1UL << (shift - 1);
            uint64_t rem = u & ((half << 1) - 1);
            u >>= shift;
            if (rem > half || (rem == half && (u & 1)))
                u++;
        }
        if (!u)
            errno = ERANGE;
        a.parts.sig = u;
        target = u == SIGN;
    }
    a.parts.se = (a.parts.se & 0x8000) | target;
    return a.value;
#endif
}

// Even the x87 format spans fewer than 32768 powers of two. Saturate
// before converting the long exponent to avoid wrapping at LONG_MIN.
static int bounded_power(long power) {
    return power > 65536 ? 65536 : power < -65536 ? -65536 : (int)power;
}
float scalbnf(float x, int n) {
    return ldexpf(x, n);
}
double scalbn(double x, int n) {
    return ldexp(x, n);
}
long double scalbnl(long double x, int n) {
    return ldexpl(x, n);
}
float scalblnf(float x, long n) {
    return ldexpf(x, bounded_power(n));
}
double scalbln(double x, long n) {
    return ldexp(x, bounded_power(n));
}
long double scalblnl(long double x, long n) {
    return ldexpl(x, bounded_power(n));
}

int ilogbl(long double x) {
    if (!x || !isfinite(x)) {
        errno = EDOM;
        return !x ? FP_ILOGB0 : isnan(x) ? FP_ILOGBNAN : INT_MAX;
    }
    int e;
    frexpl(x, &e);
    return e - 1;
}
int ilogbf(float x) {
    return ilogbl(x);
}
int ilogb(double x) {
    return ilogbl(x);
}
long double logbl(long double x) {
    if (!x) {
        errno = ERANGE;
        return -INFINITY;
    }
    if (!isfinite(x))
        return fabsl(x);
    return ilogbl(x);
}
float logbf(float x) {
    return (float)logbl(x);
}
double logb(double x) {
    return (double)logbl(x);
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

// Reduce log to 2*atanh((m-1)/(m+1)), with |z| <= 0.2 including log1p.
static const long double ln2 = 0.693147180559945309417232121458176568L;
static long double log_ratio(long double z) {
    long double z2 = z * z, s = 0;
    for (int i = 29; i > 0; i -= 2)
        s = 1.0L / i + s * z2;
    return 2 * z * s;
}
static long double logarithm(double x) {
    int e;
    long double m = frexp(x, &e);
    if (m < 0.70710678118654752440L) {
        m *= 2;
        e--;
    }
    return e * ln2 + log_ratio((m - 1) / (m + 1));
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
double log1p(double x) {
    if (x <= -1 || (bits(x) & EXP) == EXP)
        return log(1 + x);
    if (x >= -0.25 && x <= 0.5)
        return log_ratio((long double)x / (2.0L + x));
    // Account for the rounding error in 1+x. Its square is negligible.
    double u = 1 + x;
    return logarithm(u) + (x - ((long double)u - 1)) / u;
}
// Keep the leading factor separate so exp(x)-1 retains tiny arguments.
// The remainder after term 22 is below 2^-73 for |x| <= 1.
static long double exp_delta(long double x) {
    long double s = 1;
    for (int j = 22; j > 1; j--)
        s = 1 + s * x / j;
    return x * s;
}
static double exponential(long double x) {
    if (x > 710 || x < -746) {
        errno = ERANGE;
        return x > 0 ? real(EXP) : 0;
    }
    int k = (int)(x / ln2 + (x < 0 ? -0.5L : 0.5L));
    return ldexp((double)(1 + exp_delta(x - k * ln2)), k);
}
double exp(double x) {
    if ((bits(x) & EXP) == EXP)
        return x < 0 ? 0 : x;
    return exponential(x);
}
double expm1(double x) {
    if (fabs(x) <= 1)
        return exp_delta(x);
    if (x < -38)
        return -1;
    return exp(x) - 1;
}
// For a = |x| and u = exp(a)-1, use 1-exp(-a) = u/(1+u).
// At a >= 20 the reciprocal term is below half an ulp. Subtract
// ln(2) before exponentiation to avoid overflowing exp(a) early.
static double hyperbolic(double x, int odd) {
    double a = fabs(x);
    if (x != x || a == real(EXP))
        return odd ? x : a;
    double y;
    if (a >= 20)
        y = exponential((long double)a - ln2);
    else {
        long double u = expm1(a);
        y = odd ? (u + u / (1 + u)) / 2 : 1 + u * u / (2 * (1 + u));
    }
    return odd ? copysign(y, x) : y;
}
double sinh(double x) {
    return hyperbolic(x, 1);
}
double cosh(double x) {
    return hyperbolic(x, 0);
}
double tanh(double x) {
    double a = fabs(x);
    if (x != x)
        return x;
    if (a >= 20)
        return copysign(1, x);
    long double u = expm1(2 * a);
    return copysign(u / (2 + u), x);
}
double asinh(double x) {
    double a = fabs(x);
    if ((bits(x) & EXP) == EXP)
        return x;
    if (a > 0x1p28)
        return copysign(logarithm(a) + ln2, x);
    return copysign(log1p(a + a * a / (1 + sqrt(1 + a * a))), x);
}
double acosh(double x) {
    if (x < 1)
        return domain();
    if ((bits(x) & EXP) == EXP)
        return x;
    if (x > 0x1p28)
        return logarithm(x) + ln2;
    double u = x - 1;
    return log1p(u + sqrt(u * (x + 1)));
}
double atanh(double x) {
    double a = fabs(x);
    if (a > 1)
        return domain();
    if (a == 1) {
        errno = ERANGE;
        return copysign(real(EXP), x);
    }
    return copysign(0.5 * log1p(2 * a / (1 - a)), x);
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

double sqrt(double x) {
    if (x < 0)
        return domain();
    if (!x || (bits(x) & EXP) == EXP)
        return x;
    int e;
    uint64_t m = (bits(frexp(x, &e)) & FRAC) | (1UL << 52);
    e--;
    if (e % 2) {
        m <<= 1;
        e--;
    }
    // Digit-by-digit square root of m << 52. A trial bit changes the
    // square from (2r)^2 to (2r+1)^2, a difference of 4r + 1.
    uint64_t root = 0, rem = 0;
    for (int i = 52; i >= 0; i--) {
        rem <<= 2;
        if (i >= 26)
            rem |= (m >> (2 * (i - 26))) & 3;
        uint64_t trial = (root << 2) | 1;
        root <<= 1;
        if (rem >= trial) {
            rem -= trial;
            root++;
        }
    }
    if (rem > root)
        root++;
    return ldexp((double)root, e / 2 - 52);
}

float sqrtf(float x) {
    // 53 bits suffice to distinguish every binary32 square root from
    // a rounding midpoint. Squaring such a midpoint takes at most 50.
    return (float)sqrt(x);
}

long double sqrtl(long double x) {
#ifdef __LONG_DOUBLE_64__
    return sqrt(x);
#else
    if (x < 0)
        return domain();
    if (x == 0 || !isfinite(x))
        return x;
    int e;
    Extended a = {frexpl(x, &e)};
    e--;
    uint64_t sig = a.parts.sig;
    // For odd e, form sig << 64 and reduce e by one. For even e the
    // radicand is sig << 63. Both give a 64-bit normalized root.
    int odd = e % 2 != 0;
    uint64_t high = odd ? sig : sig >> 1, low = odd ? 0 : sig << 63;
    e = (e - odd) / 2;
    uint64_t r = 0, rem = 0, carry = 0;
    for (int i = 0; i < 64; i++) {
        // The unshifted remainder is at most 2*r, so only the last
        // iteration can leave a high word. Keep the trial's carry too.
        carry = rem >> 62;
        rem = (rem << 2) | (high >> 62);
        high = (high << 2) | (low >> 62);
        low <<= 2;
        uint64_t trial = (r << 2) | 1, top = r >> 62;
        r <<= 1;
        if (carry > top || (carry == top && rem >= trial)) {
            carry -= top + (rem < trial);
            rem -= trial;
            r++;
        }
    }
    // The exact midpoint square is r*r+r+1/4. The remainder is integral.
    if ((carry || rem > r) && ++r == 0) {
        r = SIGN;
        e++;
    }
    a.parts.sig = r;
    a.parts.se = e + 16383;
    return a.value;
#endif
}

// Scale by the larger coordinate before squaring. When the ratio is
// below 2^-34 its square cannot affect the rounded extended result.
long double hypotl(long double x, long double y) {
    if (isinf(x) || isinf(y))
        return INFINITY;
    if (isnan(x) || isnan(y))
        return x + y;
    x = fabsl(x);
    y = fabsl(y);
    long double a = fmaxl(x, y), b = fminl(x, y);
    if (!b || b < a * 0x1p-34L)
        return a;
    long double q = b / a;
    long double result = a * sqrtl(1 + q * q);
    if (isinf(result))
        errno = ERANGE;
    return result;
}
double hypot(double x, double y) {
    double result = (double)hypotl(x, y);
    if (isinf(result) && isfinite(x) && isfinite(y))
        errno = ERANGE;
    return result;
}
float hypotf(float x, float y) {
    float result = (float)hypotl(x, y);
    if (isinf(result) && isfinite(x) && isfinite(y))
        errno = ERANGE;
    return result;
}
float cabsf(float complex x) {
    return hypotf(crealf(x), cimagf(x));
}
double cabs(double complex x) {
    return hypot(creal(x), cimag(x));
}
long double cabsl(long double complex x) {
    return hypotl(creall(x), cimagl(x));
}

// Compute the larger component first so subtraction of nearly equal
// numbers cannot erase the smaller one. The sign of y selects the side
// of the branch cut, even when y is negative zero.
long double complex csqrtl(long double complex z) {
    long double x = creall(z), y = cimagl(z);
    if (isinf(y))
        return CMPLXL(INFINITY, y);
    if (isinf(x)) {
        if (x > 0)
            return CMPLXL(x, isnan(y) ? y : copysignl(0, y));
        return CMPLXL(isnan(y) ? y : 0, copysignl(INFINITY, y));
    }
    if (isnan(x) || isnan(y))
        return CMPLXL(NAN, NAN);
    if (!y) {
        if (x < 0)
            return CMPLXL(0, copysignl(sqrtl(-x), y));
        return CMPLXL(sqrtl(fabsl(x)), y);
    }
    long double a = fabsl(x), b = fabsl(y);
    long double scale = fmaxl(a, b);
    // Normalize before computing the magnitude. Both an overflowing
    // hypot and halving the least subnormal would lose finite roots.
    long double p = a / scale, q = b / scale;
    long double big = sqrtl(scale) * sqrtl((sqrtl(p * p + q * q) + p) * 0.5L);
    long double small = b / (2 * big);
    if (x < 0)
        return CMPLXL(small, copysignl(big, y));
    return CMPLXL(big, copysignl(small, y));
}
double complex csqrt(double complex z) {
    return (double complex)csqrtl(z);
}
float complex csqrtf(float complex z) {
    return (float complex)csqrtl(z);
}

static const long double pi = 3.141592653589793238462643383279502884L;
// Reduce to |x| <= tan(pi/8) before the alternating expansion.
static long double acute(long double x) {
    long double offset = 0;
    if (x > 0.4142135623730950488L) {
        offset = pi / 4;
        x = (x - 1) / (x + 1);
    }
    long double s = 0;
    for (int i = 55; i > 0; i -= 2)
        s = 1.0L / i - x * x * s;
    return offset + x * s;
}
long double atan2l(long double y, long double x) {
    if (isnan(x) || isnan(y))
        return x + y;
    int negative = signbit(x);
    if (!y)
        return copysignl(negative ? pi : 0, y);
    if (!x)
        return copysignl(pi / 2, y);
    long double a = fabsl(x), b = fabsl(y);
    // A ratio at most one avoids overflow. The diagonal case includes
    // two infinite magnitudes, for which a/b would be indeterminate.
    long double t;
    if (a == b)
        t = pi / 4;
    else if (b < a)
        t = acute(b / a);
    else
        t = pi / 2 - acute(a / b);
    return copysignl(negative ? pi - t : t, y);
}
float atan2f(float y, float x) {
    return (float)atan2l(y, x);
}
double atan2(double y, double x) {
    return (double)atan2l(y, x);
}
float atanf(float x) {
    return atan2f(x, 1);
}
double atan(double x) {
    return atan2(x, 1);
}
long double atanl(long double x) {
    return atan2l(x, 1);
}

// Function forms remain addressable when the constant-expression macros
// in complex.h are suppressed, for instance in a table of callbacks.
#define COMPONENTS(T, S, MAKE, COPY)                                                               \
    T(creal##S)(T complex z) {                                                                     \
        return creal##S(z);                                                                        \
    }                                                                                              \
    T(cimag##S)(T complex z) {                                                                     \
        return cimag##S(z);                                                                        \
    }                                                                                              \
    T complex(conj##S)(T complex z) {                                                              \
        return conj##S(z);                                                                         \
    }                                                                                              \
    T complex cproj##S(T complex z) {                                                              \
        T x = creal##S(z), y = cimag##S(z);                                                        \
        if (isinf(x) || isinf(y))                                                                  \
            return MAKE(INFINITY, COPY(0, y));                                                     \
        return z;                                                                                  \
    }                                                                                              \
    T carg##S(T complex z) {                                                                       \
        return atan2##S(cimag##S(z), creal##S(z));                                                 \
    }
COMPONENTS(float, f, CMPLXF, copysignf)
COMPONENTS(double, , CMPLX, copysign)
COMPONENTS(long double, l, CMPLXL, copysignl)
#undef COMPONENTS

static double complement(double x) {
    return sqrt((double)((1.0L - x) * (1.0L + x)));
}
double asin(double x) {
    if (fabs(x) > 1)
        return domain();
    return atan2(x, complement(x));
}
double acos(double x) {
    if (fabs(x) > 1)
        return domain();
    return atan2(complement(x), x);
}

// Payne-Hanek reduction. The limbs are floor(2^1280 * 2/pi) in
// little-endian order, computed with Machin's arctangent identity.
static const unsigned two_over_pi[40] = {
    0x9af4361du, 0xf0cfbc20u, 0xfc7b6babu, 0x56033046u, 0x1f8d5d08u, 0x6bfb5fb1u, 0x8a5292eau,
    0x3d0739f7u, 0xebe5f17bu, 0x7527bac7u, 0x9e5fea2du, 0x4f463f66u, 0x27cb09b7u, 0x6d367ecfu,
    0x5a0a6d1fu, 0xef2f118bu, 0xde05980fu, 0x1ff897ffu, 0xbdf9283bu, 0x9c845f8bu, 0x835339f4u,
    0x3991d639u, 0xb45f7e41u, 0xe99c7026u, 0x2ebb4484u, 0xe88235f5u, 0xb129a73eu, 0xfe1deb1cu,
    0x09d1921cu, 0x06492eeau, 0x424dd2e0u, 0xb7246e3au, 0xdebbc561u, 0xfe5163abu, 0x3c439041u,
    0xdb629599u, 0xf534ddc0u, 0xfc2757d1u, 0x4e441529u, 0xa2f9836eu};
static int product_bit(unsigned *product, int index) {
    return (product[index / 32] >> (index % 32)) & 1;
}
static long double reduce_angle(double x, int *quadrant) {
    if (x <= pi / 4) {
        *quadrant = 0;
        return x;
    }
    int exp;
    uint64_t sig = (bits(frexp(x, &exp)) & FRAC) | (1UL << 52);
    unsigned product[42] = {0};
    for (int part = 0; part < 2; part++) {
        uint64_t m = (unsigned)sig, carry = 0;
        for (int i = 0; i < 40; i++) {
            carry += m * two_over_pi[i] + product[i + part];
            product[i + part] = carry;
            carry >>= 32;
        }
        product[40 + part] = carry;
        sig >>= 32;
    }
    int split = 1280 + 53 - exp;
    int up = product_bit(product, split - 1);
    int q = product_bit(product, split) + 2 * product_bit(product, split + 1);
    *quadrant = (q + up) & 3;
    // When rounding up, complement the fractional bits before conversion.
    // This preserves precision for arguments very close to multiples of pi/2.
    if (up) {
        uint64_t carry = 1;
        for (int j = 0; j < 42; j++) {
            carry += ~product[j];
            product[j] = carry;
            carry >>= 32;
        }
    }
    long double frac = 0;
    for (int j = split - 160; j < split; j++)
        frac = (frac + product_bit(product, j)) * 0.5L;
    return (up ? -frac : frac) * (pi / 2);
}
static double trig(double x, int which) {
    if (x != x)
        return x;
    if ((bits(x) & EXP) == EXP)
        return domain();
    if (!x)
        return which == 1 ? 1 : x;
    int q;
    long double r = reduce_angle(fabs(x), &q);
    long double z = -r * r, s = 1, c = 1;
    for (int j = 22; j >= 2; j -= 2) {
        s = 1 + z * s / (j * (j + 1));
        c = 1 + z * c / (j * (j - 1));
    }
    s *= r;
    if (q & 1) {
        long double t = c;
        c = -s;
        s = t;
    }
    if (q & 2) {
        s = -s;
        c = -c;
    }
    if (x < 0)
        s = -s;
    if (which == 0)
        return s;
    if (which == 1)
        return c;
    return s / c;
}
double sin(double x) {
    return trig(x, 0);
}
double cos(double x) {
    return trig(x, 1);
}
double tan(double x) {
    return trig(x, 2);
}
