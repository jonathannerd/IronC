#include <float.h>
#include <stdarg.h>
#include <stdint.h>
_Static_assert(sizeof(long double) == 16 && _Alignof(long double) == 16, "x87 storage");
_Static_assert(_Generic(0.1L, long double: 1, default: 0), "long double rank");
static long double f(long double x) {
    return x + 1.0L;
}
static long double join(int b, long double x, long double y) {
    return (b ? x : y) / 2.0L;
}
static long double sum(int n, ...) {
    va_list ap;
    va_start(ap, n);
    long double v = 0;
    for (int i = 0; i < n; i++) {
        int x = va_arg(ap, int);
        long double y = va_arg(ap, long double);
        v += x * y;
    }
    va_end(ap);
    return v;
}
static long double constants[] = {
    1 + LDBL_EPSILON, 0.125f - 0.625L, -3.5L * 12,     (long double)UINT64_MAX, LDBL_TRUE_MIN,
    LDBL_MIN,         LDBL_MAX,        (1.0L / 3) * 3, -0.0L ? 7 : 2.5L,
};
static unsigned long top = (unsigned long)0x1.fffffffffffffffep63L;
static double narrowed = 1 + 0x1p-53L;
static int test = 1.0L < 1.0L + LDBL_EPSILON && (-0.0L || -0.25L);
int main(void) {
    volatile double long v = 1.0L;
    long double eps = 0x1p-63L;
    if ((v + eps) - v != eps || f(eps) - 1.0L != eps || f(41) != 42)
        return 1;
    if (join(0, 3, 7) != 3.5L || join(1, 3, 7) != 1.5L)
        return 2;
    long double a = 5.25L;
    if ((int)-a != -5 || (unsigned)a != 5 || (double)a != 5.25 || (float)-a != -5.25f)
        return 3;
    if (++a != 6.25L || a++ != 6.25L || a != 7.25L || (a -= 2.25L) != 5 || (a *= 4) != 20)
        return 4;
    long double b = (long double)UINT64_MAX;
    if ((uint64_t)b != UINT64_MAX || b - 0x1p63L != 0x7fffffffffffffffL ||
        (long)-0x1p63L != INT64_MIN)
        return 5;
    if (sum(7, 1, 1.0L, 2, 2.0L, 3, 3.0L, 4, 4.0L, 5, 5.0L, 6, 6.0L, 7, 7.0L) != 140)
        return 6;
    long double z = -0.0L;
    if (z || (_Bool)z || !a || !(_Bool)eps)
        return 7;
    long double data[3] = {1.5L, -0.5L, 3.0L};
    long double *p = data;
    for (int j = 0; j < 64; j++) {
        f(v);
        *p = (*p + data[2]) - data[2];
    }
    if (*p != 1.5L || data[1] >= *p || !(data[2] > data[1]) || !(-*p <= -1.5L))
        return 8;
    if (0x1p4000L / 0x1p3999L != 2.0L || 0x1p-4000L * 0x1p4000L != 1.0L)
        return 9;
    if (constants[0] - v != eps || constants[1] != -0.5L || constants[2] != -42 ||
        constants[3] != b || constants[7] != 1 || constants[8] != 2.5L)
        return 10;
    if (constants[4] <= 0 || constants[4] * 0x1p63L != constants[5] ||
        constants[6] / 0x1p16383L != 2.0L - eps || LDBL_MANT_DIG != 64 || DECIMAL_DIG != 21)
        return 11;
    if (top != UINT64_MAX || narrowed != 1 || !test)
        return 12;
    return 0;
}
