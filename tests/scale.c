#include <errno.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <tgmath.h>

static int extreme_mismatches;
#define EDGE(T, S, MIN, MAX, TINY, PREC)                                                           \
    do {                                                                                           \
        int e;                                                                                     \
        volatile T z = 0, neg = -0.0, lo = TINY, inf = INFINITY, nan = NAN;                        \
        if (!signbit(frexp##S(neg, &e)) || !signbit(ldexp##S(neg, INT_MAX)) ||                     \
            !signbit(scalbln##S(neg, LONG_MIN)) || signbit(scalbn##S(z, INT_MIN)))                 \
            return 1;                                                                              \
        if (frexp##S(lo, &e) != (T)0.5 || e != MIN - PREC + 1 || ldexp##S((T)0.5, e) != lo)        \
            return 2;                                                                              \
        if (ilogb##S(lo) != MIN - PREC || logb##S(-lo) != MIN - PREC || logb##S(-inf) != inf)      \
            return 3;                                                                              \
        if (scalbn##S(-lo, -1) != 0 || !signbit(scalbn##S(-lo, -1)) ||                             \
            ldexp##S(3 * lo, -1) != 2 * lo || ldexp##S(5 * lo, -1) != 2 * lo ||                    \
            ldexp##S(7 * lo, -1) != 4 * lo)                                                        \
            return 4;                                                                              \
        if (scalbln##S(1, LONG_MAX) != inf || scalbln##S(-1, LONG_MIN) != 0 ||                     \
            !signbit(scalbln##S(-1, LONG_MIN)) || scalbn##S(-1, INT_MAX) != -inf)                  \
            extreme_mismatches |= sizeof(T);                                                       \
        if (ldexp##S(-inf, INT_MIN) != -inf || !isnan(frexp##S(nan, &e)) ||                        \
            !isnan(logb##S(nan)) || !isnan(ldexp##S(nan, 1)))                                      \
            return 6;                                                                              \
        if (ldexp##S((T)0.5, MAX) == inf || ldexp##S((T)0.5, MAX + 1) != inf)                      \
            return 7;                                                                              \
    } while (0)
#ifdef TEST_ERRNO
#define ERRORS(T, S)                                                                               \
    do {                                                                                           \
        volatile T zero = 0;                                                                       \
        errno = 0;                                                                                 \
        if (ilogb##S(zero) != FP_ILOGB0 || errno != EDOM)                                          \
            return 8;                                                                              \
        errno = 0;                                                                                 \
        if (ilogb##S(NAN) != FP_ILOGBNAN || errno != EDOM)                                         \
            return 9;                                                                              \
        errno = 0;                                                                                 \
        if (ilogb##S(-INFINITY) != INT_MAX || errno != EDOM)                                       \
            return 10;                                                                             \
        errno = 0;                                                                                 \
        if (logb##S(-zero) != -INFINITY || errno != ERANGE)                                        \
            return 11;                                                                             \
        errno = 0;                                                                                 \
        if (ldexp##S(-1, INT_MIN) != 0 || errno != ERANGE)                                         \
            return 12;                                                                             \
        errno = 0;                                                                                 \
        if (scalbln##S(1, LONG_MAX) != INFINITY || errno != ERANGE)                                \
            return 13;                                                                             \
        errno = 0;                                                                                 \
        if (scalbln##S(zero, LONG_MAX) != 0 || errno)                                              \
            return 14;                                                                             \
    } while (0)
#endif

#ifdef DUMP_SCALE
static unsigned char data[160000];
static int count;
static void put(const void *x, int n) {
    memcpy(data + count, x, n);
    count += n;
}
// Include every right shift in the gradual-underflow interval. Alternate
// directions and values either side of halfway, including carry to normal.
#define SWEEP(T, S, MIN, MAX, PREC, EPS, B)                                                        \
    do {                                                                                           \
        const T fractions[] = {0.5, 0.5 + EPS / 2, 0.625, 0.75, 0.75 + EPS, 1 - EPS / 2};          \
        for (int j = -7; j <= PREC + 2; j++) {                                                     \
            int specials[] = {MAX + 1, MAX, MAX - 1, 1, 0, -1, MIN + 1};                           \
            int power = j < 0 ? specials[j + 7] : MIN - j;                                         \
            for (int i = 0; i < 12; i++) {                                                         \
                T v = i % 2 ? -fractions[i / 2] : fractions[i / 2];                                \
                T a = ldexp##S(v, power), b = scalbn##S(v, power), c = scalbln##S(v, power);       \
                if (a != b || a != c || !!signbit(a) != !!signbit(c) ||                            \
                    !!signbit(a) != !!signbit(b))                                                  \
                    return 15;                                                                     \
                int e = 0, k = 0;                                                                  \
                T f = a, l = 0;                                                                    \
                if (a != 0 && isfinite(a)) {                                                       \
                    f = frexp##S(a, &e);                                                           \
                    k = ilogb##S(a);                                                               \
                    l = logb##S(a);                                                                \
                    if (e != k + 1 || l != k || ldexp##S(f, e) != a || fabs##S(f) < 0.5 ||         \
                        fabs##S(f) >= 1)                                                           \
                        return 16;                                                                 \
                }                                                                                  \
                put(&a, B);                                                                        \
                put(&f, B);                                                                        \
                put(&l, B);                                                                        \
                put(&e, 4);                                                                        \
                put(&k, 4);                                                                        \
            }                                                                                      \
        }                                                                                          \
    } while (0)
static int dump(void) {
    SWEEP(float, f, FLT_MIN_EXP, FLT_MAX_EXP, FLT_MANT_DIG, FLT_EPSILON, 4);
    SWEEP(double, , DBL_MIN_EXP, DBL_MAX_EXP, DBL_MANT_DIG, DBL_EPSILON, 8);
    SWEEP(long double, l, LDBL_MIN_EXP, LDBL_MAX_EXP, LDBL_MANT_DIG, LDBL_EPSILON, 10);
    return fwrite(data, 1, count, stdout) == (size_t)count ? 0 : 17;
}
#endif
int main(void) {
    EDGE(float, f, FLT_MIN_EXP, FLT_MAX_EXP, FLT_TRUE_MIN, FLT_MANT_DIG);
    EDGE(double, , DBL_MIN_EXP, DBL_MAX_EXP, DBL_TRUE_MIN, DBL_MANT_DIG);
    EDGE(long double, l, LDBL_MIN_EXP, LDBL_MAX_EXP, LDBL_TRUE_MIN, LDBL_MANT_DIG);
#ifdef TEST_ERRNO
    if (extreme_mismatches)
        return 5;
    ERRORS(float, f);
    ERRORS(double, );
    ERRORS(long double, l);
#endif
    int i = 1, e;
    float x = frexp((float)i++, &e);
    if (x != 0.5f || i != 2 || e != 1 || sizeof(ldexp(x, 1)) != sizeof(float) ||
        sizeof(logb(x)) != sizeof(float) || sizeof(scalbln(1, 1L)) != sizeof(double))
        return 18;
#if LDBL_MANT_DIG == 64
    long double y = frexp(0x1p-12000L, &e);
    if (y != 0.5L || e != -11999 || scalbn(y, e) != 0x1p-12000L || ilogb(y) != -1)
        return 19;
#endif
#ifdef DUMP_SCALE
#ifndef TEST_ERRNO
    putchar(extreme_mismatches);
#endif
    return dump();
#else
    return 0;
#endif
}
