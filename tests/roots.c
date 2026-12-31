#include <complex.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(T, S, SMALL, MAXIMUM)                                                                \
    do {                                                                                           \
        volatile T zero = 0, hi = MAXIMUM, lo = SMALL, inf = INFINITY, nan = NAN;                  \
        if (!signbit(sqrt##S(-zero)) || sqrt##S(inf) != inf || !isnan(sqrt##S(nan)) ||             \
            !isnan(sqrt##S(-hi)) || sqrt##S(4) != 2 || !(sqrt##S(lo) > lo))                        \
            return 1;                                                                              \
        if (hypot##S(-3, 4) != 5 || hypot##S(-hi, zero) != hi || hypot##S(hi, lo) != hi ||         \
            signbit(hypot##S(-zero, -zero)) || hypot##S(-inf, nan) != inf ||                       \
            !isnan(hypot##S(nan, 0)))                                                              \
            return 2;                                                                              \
        if (cabs##S((T complex)(-3 + 4 * I)) != 5 || cabs##S((T complex)(-zero)) != 0)             \
            return 3;                                                                              \
    } while (0)

#ifdef DUMP_ROOTS
// The driver sends the input bits too. The checker recovers their exact
// integer significands without converting x87 values to Python floats.
static uint64_t state = 885733;
static uint64_t draw(void) {
    state = state * 6364136223846793005UL + 1442695040888963407UL;
    return state;
}
static unsigned char data[768 * 5 * (4 + 8 + 10)];
static int count;
static void put(const void *p, int bytes) {
    memcpy(data + count, p, bytes);
    count += bytes;
}
static int exponent(int limit, int j) {
    if (j % 12 == 0)
        return 0;
    if (j % 12 == 1)
        return 1;
    if (j % 12 == 2)
        return limit - 1;
    return draw() % limit;
}
static long double ext(int e) {
    uint64_t sig = draw() >> 1;
    if (e)
        sig |= 1UL << 63;
    uint16_t se = e;
    long double x = 0;
    memcpy(&x, &sig, 8);
    memcpy((unsigned char *)&x + 8, &se, 2);
    return x;
}
#define RECORD(T, S, X, Y, B)                                                                      \
    do {                                                                                           \
        T x = X, y = Y;                                                                            \
        T r = sqrt##S(x), h = hypot##S(x, -y), a = cabs##S((T complex)x - y * I);                  \
        put(&x, B);                                                                                \
        put(&y, B);                                                                                \
        put(&r, B);                                                                                \
        put(&h, B);                                                                                \
        put(&a, B);                                                                                \
    } while (0)
static int dump(void) {
    for (int j = 0; j < 768; j++) {
        int e = exponent(255, j);
        uint32_t f = (uint32_t)e << 23 | (draw() >> 41);
        uint32_t g = (uint32_t)(j % 3 ? e : exponent(255, j + 1)) << 23 | (draw() >> 41);
        float x1, y1;
        memcpy(&x1, &f, 4);
        memcpy(&y1, &g, 4);
        RECORD(float, f, x1, y1, 4);
        e = exponent(2047, j);
        uint64_t u = (uint64_t)e << 52 | (draw() >> 12);
        uint64_t v = (uint64_t)(j % 3 ? e : exponent(2047, j + 1)) << 52 | (draw() >> 12);
        double x2, y2;
        memcpy(&x2, &u, 8);
        memcpy(&y2, &v, 8);
        RECORD(double, , x2, y2, 8);
        e = exponent(32767, j);
        long double x3 = ext(e), y3 = ext(j % 3 ? e : exponent(32767, j + 1));
        RECORD(long double, l, x3, y3, 10);
    }
    return count == sizeof data && fwrite(data, 1, count, stdout) == sizeof data ? 0 : 4;
}
#endif

int main(void) {
    CHECK(float, f, FLT_TRUE_MIN, FLT_MAX);
    CHECK(double, , DBL_TRUE_MIN, DBL_MAX);
    CHECK(long double, l, LDBL_TRUE_MIN, LDBL_MAX);
#if LDBL_MANT_DIG == 64
    if (sqrtl(0x1p-16444L) != 0x1p-8222L || sqrtl(0x1p+16382L) != 0x1p+8191L)
        return 5;
#endif
#ifdef TEST_ERRNO
    errno = 0;
    if (!isnan(sqrtl(-1)) || errno != EDOM)
        return 6;
    errno = 0;
    if (!isinf(hypotf(FLT_MAX, FLT_MAX)) || errno != ERANGE)
        return 7;
    errno = 0;
    if (!isinf(hypot(DBL_MAX, DBL_MAX)) || errno != ERANGE)
        return 8;
    errno = 0;
    if (!isinf(hypotl(LDBL_MAX, LDBL_MAX)) || errno != ERANGE)
        return 9;
#endif
#ifdef DUMP_ROOTS
    return dump();
#else
    return 0;
#endif
}
