#include <float.h>
#include <math.h>
#include <stdio.h>

static float a[] = {0,        -0.0f,      FLT_TRUE_MIN, -FLT_TRUE_MIN, FLT_MIN, -FLT_MAX,
                    INFINITY, -HUGE_VALF, NAN};
static double b[] = {0,        -0.0,      DBL_TRUE_MIN, -DBL_TRUE_MIN, DBL_MIN, -DBL_MAX,
                     HUGE_VAL, -HUGE_VAL, NAN};
static long double c[] = {
    0, -0.0L, LDBL_TRUE_MIN, -LDBL_TRUE_MIN, LDBL_MIN, -LDBL_MAX, HUGE_VALL, -HUGE_VALL, NAN};
static int calls;
static double once(double x) {
    calls++;
    return x;
}
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        int k = fpclassify(x);                                                                     \
        putchar(k == FP_NAN         ? 'N'                                                          \
                : k == FP_INFINITE  ? 'I'                                                          \
                : k == FP_SUBNORMAL ? 'S'                                                          \
                : k == FP_ZERO      ? 'Z'                                                          \
                                    : 'F');                                                             \
        putchar(signbit(x) ? '-' : '+');                                                           \
        putchar(isfinite(x) ? 'f' : '.');                                                          \
        putchar(isinf(x) ? 'i' : '.');                                                             \
        putchar(isnan(x) ? 'n' : '.');                                                             \
        putchar(isnormal(x) ? 'r' : '.');                                                          \
    } while (0)
#define REL(x, y)                                                                                  \
    do {                                                                                           \
        putchar(isless(x, y) ? '1' : '0');                                                         \
        putchar(islessequal(x, y) ? '1' : '0');                                                    \
        putchar(isgreater(x, y) ? '1' : '0');                                                      \
        putchar(isgreaterequal(x, y) ? '1' : '0');                                                 \
        putchar(islessgreater(x, y) ? '1' : '0');                                                  \
        putchar(isunordered(x, y) ? '1' : '0');                                                    \
    } while (0)
int main(void) {
    for (int i = 0; i < 9; i++) {
        CHECK(a[i]);
        CHECK(b[i]);
        CHECK(c[i]);
        for (int j = 0; j < 9; j++) {
            REL(a[i], a[j]);
            REL(b[i], b[j]);
            REL(c[i], c[j]);
            REL(a[i], b[j]);
            REL(b[i], c[j]);
        }
        putchar('\n');
    }
    if (!isfinite(once(1.0)) || calls != 1 || !isunordered(once(NAN), once(0.0)) || calls != 3 ||
        !signbit(once(-0.0)) || calls != 4 || !islessgreater(once(2.0), once(3.0)) || calls != 6)
        return 1;
    static double narrow = (double)HUGE_VALL;
    static float small = (float)-HUGE_VAL;
    static long double minus = -1.0L / HUGE_VALL, negative = -HUGE_VALL + 1.0L;
    if (!isinf(narrow) || !isinf(small) || !signbit(small) || !signbit(minus) || minus ||
        !isinf(negative) || !signbit(negative))
        return 2;
    if (fpclassify((volatile float)FLT_TRUE_MIN) != FP_SUBNORMAL ||
        fpclassify((double)FLT_TRUE_MIN) != FP_NORMAL)
        return 3;
    static long double product = -2.0L * HUGE_VALL, nan_value = (long double)NAN;
    if (!isinf(product) || !signbit(product) || !isnan(nan_value))
        return 4;
    return 0;
}
