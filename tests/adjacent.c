#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Each format has a different step at one. A narrower comparison
// would return one for both of the nexttoward checks below.
#define CHECK(T, S, SMALL, MINIMUM, MAXIMUM, EPS)                                                  \
    do {                                                                                           \
        volatile T p = 0, n = -0.0, lo = SMALL, min = MINIMUM, max = MAXIMUM, inf = INFINITY,      \
                   nan = NAN;                                                                      \
        if (!signbit(nextafter##S(p, n)) || signbit(nextafter##S(n, p)) ||                         \
            !signbit(nextafter##S(-lo, p)) || signbit(nextafter##S(lo, n)))                        \
            return 1;                                                                              \
        if (nextafter##S(n, 1) != lo || nextafter##S(p, -1) != -lo ||                              \
            nextafter##S(min, p) != min - lo || nextafter##S(min - lo, inf) != min ||              \
            nextafter##S(-min, n) != lo - min || nextafter##S(lo - min, -inf) != -min)             \
            return 2;                                                                              \
        if (nextafter##S(max, inf) != inf || nextafter##S(-max, -inf) != -inf ||                   \
            nextafter##S(inf, 0) != max || nextafter##S(-inf, 0) != -max ||                        \
            nextafter##S(-inf, -inf) != -inf)                                                      \
            return 3;                                                                              \
        if (nextafter##S(1, 0) != 1 - EPS / 2 || nextafter##S(1, inf) != 1 + EPS ||                \
            nexttoward##S(1, 1 + LDBL_EPSILON) != 1 + EPS ||                                       \
            nexttoward##S(-1, -1 - LDBL_EPSILON) != -1 - EPS)                                      \
            return 4;                                                                              \
        if (!isnan(nextafter##S(nan, p)) || !isnan(nextafter##S(p, nan)) ||                        \
            !isnan(nexttoward##S(1, NAN)) || !isnan(fdim##S(max, nan)))                            \
            return 5;                                                                              \
        if (signbit(fabs##S(n)) || !signbit(copysign##S(p, n)) || fabs##S(-lo) != lo ||            \
            !signbit(copysign##S(nan, -1)) || signbit(fabs##S(-nan)))                              \
            return 6;                                                                              \
        if (fmin##S(nan, 42) != 42 || fmax##S(42, nan) != 42 || !isnan(fmax##S(nan, nan)) ||       \
            fmin##S(max, -inf) != -inf || fmax##S(-inf, inf) != inf || fdim##S(inf, inf) != 0 ||   \
            signbit(fdim##S(n, p)) || fdim##S(min, lo) != min - lo)                                \
            return 7;                                                                              \
    } while (0)

#ifdef TEST_ERRNO
#define RANGE(T, S, LO, HI)                                                                        \
    do {                                                                                           \
        volatile T hi = HI, lo = LO, zero = 0;                                                     \
        errno = 0;                                                                                 \
        if (!isinf(nextafter##S(hi, INFINITY)) || errno != ERANGE)                                 \
            return 8;                                                                              \
        errno = 0;                                                                                 \
        if (nextafter##S(-lo, 0) != 0 || errno != ERANGE)                                          \
            return 9;                                                                              \
        errno = 0;                                                                                 \
        if (nexttoward##S(zero, -1) != -lo || errno != ERANGE)                                     \
            return 10;                                                                             \
        errno = 0;                                                                                 \
        if (!isinf(fdim##S(hi, -hi)) || errno != ERANGE)                                           \
            return 11;                                                                             \
        errno = 0;                                                                                 \
        if (nextafter##S(hi, hi) != hi || nextafter##S(INFINITY, 0) != hi || errno)                \
            return 12;                                                                             \
        if (signbit(fmax##S(zero, -zero)) || signbit(fmax##S(-zero, zero)) ||                      \
            !signbit(fmin##S(zero, -zero)) || !signbit(fmin##S(-zero, zero)))                      \
            return 13;                                                                             \
    } while (0)
#endif

#ifdef DUMP_STEPS
// Write just the value bits, excluding x87 object padding.
static unsigned char output[256 * 9 * (4 + 8 + 10)];
static int count;
static uint64_t state = 19800123;
static uint64_t draw(void) {
    state = state * 6364136223846793005UL + 1442695040888963407UL;
    return state;
}
#define PUT(T, E)                                                                                  \
    do {                                                                                           \
        T v = (E);                                                                                 \
        int bytes = sizeof(T) == 16 ? 10 : sizeof(T);                                              \
        memcpy(output + count, &v, bytes);                                                         \
        count += bytes;                                                                            \
    } while (0)
#define DUMP(T, S, X, Y)                                                                           \
    do {                                                                                           \
        T a = X, b = Y;                                                                            \
        PUT(T, nextafter##S(a, b));                                                                \
        PUT(T, nextafter##S(a, -INFINITY));                                                        \
        PUT(T, nextafter##S(a, INFINITY));                                                         \
        PUT(T, nexttoward##S(a, z));                                                               \
        PUT(T, fabs##S(a));                                                                        \
        PUT(T, copysign##S(a, b));                                                                 \
        PUT(T, fmin##S(a, b));                                                                     \
        PUT(T, fmax##S(a, b));                                                                     \
        PUT(T, fdim##S(a, b));                                                                     \
    } while (0)
static float single(void) {
    uint32_t bits = draw();
    if ((bits & 0x7f800000U) == 0x7f800000U)
        bits ^= 0x00800000U;
    float f;
    memcpy(&f, &bits, 4);
    return f;
}
static double binary64(void) {
    uint64_t bits = draw();
    if ((bits >> 52 & 2047) == 2047)
        bits ^= 1UL << 52;
    double d;
    memcpy(&d, &bits, 8);
    return d;
}
static long double extended(void) {
    uint64_t sig = draw() | (1UL << 63);
    uint16_t se = draw();
    if (!(se & 32767))
        sig &= ~(1UL << 63);
    if ((se & 32767) == 32767)
        se--;
    long double x = 0;
    memcpy(&x, &sig, 8);
    memcpy((unsigned char *)&x + 8, &se, 2);
    return x;
}
static int dump(void) {
    for (int i = 0; i < 256; i++) {
        long double z = extended();
        DUMP(float, f, single(), single());
        DUMP(double, , binary64(), binary64());
        DUMP(long double, l, extended(), extended());
    }
    return count == sizeof output && fwrite(output, 1, count, stdout) == sizeof output ? 0 : 14;
}
#endif
int main(void) {
    CHECK(float, f, FLT_TRUE_MIN, FLT_MIN, FLT_MAX, FLT_EPSILON);
    CHECK(double, , DBL_TRUE_MIN, DBL_MIN, DBL_MAX, DBL_EPSILON);
    CHECK(long double, l, LDBL_TRUE_MIN, LDBL_MIN, LDBL_MAX, LDBL_EPSILON);
#ifdef TEST_ERRNO
    RANGE(float, f, FLT_TRUE_MIN, FLT_MAX);
    RANGE(double, , DBL_TRUE_MIN, DBL_MAX);
    RANGE(long double, l, LDBL_TRUE_MIN, LDBL_MAX);
#endif
#ifdef DUMP_STEPS
    return dump();
#else
    return 0;
#endif
}
