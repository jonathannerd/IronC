#include <complex.h>
#include <float.h>
#include <math.h>
#include <tgmath.h>
#include <stdio.h>
#include <string.h>

#ifdef __IRONC__
#define PAIR(x, y) __iron_complex(x, y)
#else
#define PAIR(x, y) __builtin_complex(x, y)
#endif

#define CHECK(T, S, LIMIT, EPS)                                                                    \
    do {                                                                                           \
        T (*real)(T complex) = creal##S;                                                           \
        T (*imag)(T complex) = cimag##S;                                                           \
        T complex (*mirror)(T complex) = conj##S;                                                  \
        T complex (*project)(T complex) = cproj##S;                                                \
        T (*angle)(T complex) = carg##S;                                                           \
        T (*direction)(T, T) = atan2##S;                                                           \
        T (*arc)(T) = atan##S;                                                                     \
        T p = 0, n = -0.0, inf = INFINITY, nan = NAN, max = LIMIT;                                 \
        T complex z = PAIR(max, -max), w = mirror(z);                                              \
        if (real(z) != max || imag(z) != -max || real(w) != max || imag(w) != max)                 \
            return 1;                                                                              \
        if (real(project(z)) != max || imag(project(z)) != -max)                                   \
            return 2;                                                                              \
        w = project(PAIR(-inf, n));                                                                \
        if (real(w) != inf || imag(w) != 0 || !signbit(imag(w)))                                   \
            return 3;                                                                              \
        w = project(PAIR(nan, inf));                                                               \
        if (real(w) != inf || imag(w) != 0 || signbit(imag(w)))                                    \
            return 4;                                                                              \
        w = project(PAIR(nan, (T)7));                                                              \
        if (!isnan(real(w)) || imag(w) != 7)                                                       \
            return 5;                                                                              \
        if (!signbit(imag(mirror(PAIR(n, p)))) || !signbit(real(mirror(PAIR(n, p)))))              \
            return 6;                                                                              \
        if (signbit(angle(PAIR(p, p))) || !signbit(angle(PAIR(p, n))) || !signbit(arc(n)))         \
            return 7;                                                                              \
        T pi = (T)3.141592653589793238462643383279502884L;                                         \
        if (fabsl(angle(PAIR(n, n)) + pi) > 2 * EPS || fabsl(angle(PAIR(n, p)) - pi) > 2 * EPS ||  \
            fabsl(arc(inf) - pi / 2) > EPS)                                                        \
            return 8;                                                                              \
        if (fabsl(direction(-inf, inf) + pi / 4) > EPS ||                                          \
            fabsl(direction(inf, -inf) - 3 * pi / 4) > 2 * EPS ||                                  \
            fabsl(direction(-inf, -inf) + 3 * pi / 4) > 2 * EPS)                                   \
            return 9;                                                                              \
        if (!isnan(direction(nan, inf)) || !isnan(angle(PAIR(inf, nan))))                          \
            return 10;                                                                             \
        if (fabsl(angle(z) + pi / 4) > EPS || fabsl(arc((T)1) - pi / 4) > EPS)                     \
            return 11;                                                                             \
    } while (0)
#ifdef DUMP_ANGLES
static const long double values[] = {-INFINITY, -0x1p120L,  -91.L, -3.L, -1.L,      -0.42L,
                                     -0.41L,    -0x1p-120L, -0.L,  0.L,  0x1p-120L, 0.41L,
                                     0.42L,     1.L,        3.L,   91.L, 0x1p120L,  INFINITY};
#define COUNT (sizeof values / sizeof values[0])
static unsigned char output[COUNT * COUNT * 2 * (4 + 8 + 10)];
static int cursor;
#define SAVE(T, S, B)                                                                              \
    do {                                                                                           \
        T x = values[i], y = values[j];                                                            \
        T a = atan2##S(y, x), b = carg##S(PAIR(x, y));                                             \
        memcpy(output + cursor, &a, B);                                                            \
        cursor += B;                                                                               \
        memcpy(output + cursor, &b, B);                                                            \
        cursor += B;                                                                               \
    } while (0)
static int dump(void) {
    for (unsigned i = 0; i < COUNT; i++)
        for (unsigned j = 0; j < COUNT; j++) {
            SAVE(float, f, 4);
            SAVE(double, , 8);
            SAVE(long double, l, 10);
        }
    return cursor == sizeof output && fwrite(output, 1, cursor, stdout) == sizeof output ? 0 : 17;
}
#endif
int main(void) {
    CHECK(float, f, FLT_MAX, FLT_EPSILON);
    CHECK(double, , DBL_MAX, DBL_EPSILON);
    CHECK(long double, l, LDBL_MAX, LDBL_EPSILON);
    int calls = 0;
    float complex z = 1 + I;
    if (carg((calls++, z)) != atan2(1.f, 1.f) || calls != 1)
        return 12;
    if (creal(cproj((calls++, z))) != 1 || calls != 2)
        return 13;
    if (sizeof(carg(z)) != sizeof(float) || sizeof(cproj(1)) != sizeof(double complex) ||
        sizeof(atan2(1.f, 1)) != sizeof(double))
        return 14;
#if LDBL_MANT_DIG == 64
    if (atan2l(0x1p-12000L, 1) != 0x1p-12000L || atanl(0x1p-12000L) != 0x1p-12000L)
        return 15;
#endif
#ifdef DUMP_ANGLES
    return dump();
#else
    return 0;
#endif
}
