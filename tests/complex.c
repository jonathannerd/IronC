#include <complex.h>
#include <stdarg.h>
#include <string.h>

_Static_assert(sizeof(_Complex float) == 8 && _Alignof(float complex) == 4, "c64");
_Static_assert(sizeof(double complex) == 16 && _Alignof(_Complex double) == 8, "c128");
_Static_assert(_Generic(I, float complex: 1, default: 0), "imaginary unit");
_Static_assert(_Generic(1.0 + I, double complex: 1, default: 0), "precision");

static double complex table[] = {1 + 2 * I,
                                 (3 + 4 * I) * (3 - 4 * I),
                                 CMPLX(1e300, 1e300) / CMPLX(1e300, -1e300),
                                 -conj(4 + 3 * I),
                                 I ? 6 : I,
                                 {7},
                                 CMPLX(1e-300, -1e-300) / CMPLX(1e-300, 1e-300)};
static double imag = cimag(4 + 6 * I);
static long double real = (long double)CMPLX(1.25, 3);
static _Bool truth = (_Bool)I;
static int equal = CMPLX(4, 0) == 4 && I != 1 && 0 != I;
static int calls;
static double complex next(void) {
    calls++;
    return 3 + 4 * I;
}
static float complex variadic(int n, ...) {
    va_list ap;
    va_start(ap, n);
    float complex z = 0;
    for (int i = 0; i < n; i++) {
        double complex a = va_arg(ap, double complex);
        float complex b = va_arg(ap, float complex);
        z += a - b;
    }
    va_end(ap);
    return z;
}
static double complex divide(double complex z, double complex w) {
    return z / w;
}
_Static_assert(sizeof(long double complex) == 32 && _Alignof(long double complex) == 16,
               "complex x87");
_Static_assert(_Generic(1.0L + I, long double complex: 1, default: 0), "complex rank");
static long double complex w = CMPLXL(1 + 0x1p-63L, -1 - 0x1p-63L) * I;
static long double component = cimagl(conjl(CMPLXL(1.5L, 0.25L) + 2 * I));
static long double complex swap(long double complex x) {
    return conjl(x) * I;
}
static long double complex totals(int n, ...) {
    va_list ap;
    va_start(ap, n);
    long double complex z = 0;
    for (int i = 0; i < n; i++)
        z += va_arg(ap, long double complex);
    va_end(ap);
    return z;
}
#define UNIT_RATIO(x) (CMPLXL((x), (x)) / CMPLXL((x), -(x)))
static long double complex ratios[] = {UNIT_RATIO(0x1p12000L), UNIT_RATIO(0x1p-12000L),
                                       UNIT_RATIO(0x1p-16445L), UNIT_RATIO(0x1p16383L)};
static long double complex ratio(long double x) {
    return UNIT_RATIO(x);
}
int main(void) {
    if (table[0] != CMPLX(1, 2) || table[1] != 25 || table[2] != I || table[3] != CMPLX(-4, 3) ||
        table[4] != 6 || table[5] != 7 || table[6] != -I || imag != 6 || real != 1.25L || !truth ||
        !equal)
        return 1;
    double complex z = next();
    double pair[2];
    memcpy(pair, &z, sizeof z);
    if (pair[0] != 3 || pair[1] != 4 || calls != 1)
        return 2;
    if (creal(+z) != 3 || cimag(z) != 4 || (int)z != 3 || z * conj(z) != 25 ||
        5 - z != CMPLX(2, -4))
        return 3;
    float complex f = conjf(z);
    if (crealf(f) != 3 || cimagf(f) != -4 || variadic(3, z, f, z, f, z, f) != 24 * I)
        return 4;
    volatile double complex a[2] = {{0}, z};
    int i = 1;
    a[i--] *= next();
    a[1] += 5;
    a[1] /= 2;
    if (i || calls != 2 || a[1] != CMPLX(-1, 12) || a[0] || !a[1] || !(I && z) || (0 && next()) ||
        calls != 2)
        return 5;
    double x = 7;
    x += f;
    if (x != 10 || (z ? z : x) != z || !(_Bool)I || (_Bool)(0 * I) || (long double)z != 3)
        return 6;
    if (divide(CMPLX(1e300, 1e300), CMPLX(1e300, -1e300)) != I ||
        divide(CMPLX(1e-300, -1e-300), CMPLX(1e-300, 1e-300)) != -I || divide(z, z) != 1)
        return 7;
    if (25 / z != f || (z * I) != CMPLX(-4, 3) || (f *= I) != CMPLX(4, 3))
        return 8;
    long double complex unit = CMPLXL(1, 1);
    if (component != -2.25L || creall(w) - 1 != 0x1p-63L || cimagl(w) - 1 != 0x1p-63L)
        return 9;
    long double complex q = CMPLXL(3.5L, -1.25L);
    if (swap(q) != CMPLXL(-1.25L, 3.5L) || swap(swap(q)) != q || totals(3, q, unit, -q) != unit ||
        q / q != 1 || (double complex)q != CMPLX(3.5, -1.25))
        return 10;
    for (int j = 0; j < 20; j++)
        if (swap(q) - swap(q) != 0)
            return 11;
    long double exponents[] = {0x1p12000L, 0x1p-12000L, 0x1p-16445L, 0x1p16383L};
    for (int j = 0; j < 4; j++)
        if (ratios[j] != I || ratio(exponents[j]) != I)
            return 12;
    volatile long double n = 0x1p12000L;
    long double complex high = n + n * I;
    if (high / high != 1)
        return 13;
    return 0;
}
