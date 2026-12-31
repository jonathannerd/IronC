#include <tgmath.h>
#include <float.h>
#ifdef REPORT_COMPONENT
#include <stdio.h>
#endif

#if defined(__IRONC__)
#define PAIR(a, b) __iron_complex((a), (b))
#else
#define PAIR(a, b) __builtin_complex((a), (b))
#endif

#if __STDC_VERSION__ >= 201112L
#define TYPE(expr, T) _Static_assert(_Generic((expr), T: 1, default: 0), "wrong result type")
TYPE(sqrt(4), double);
TYPE(sqrt(4.f), float);
TYPE(sqrt(4.L), long double);
TYPE(sqrt(I), float complex);
TYPE(sqrt(1.0 + I), double complex);
TYPE(sqrt(1.L + I), long double complex);
TYPE(fabs(I), float);
TYPE(fabs(1.L + I), long double);
TYPE(hypot(1.f, 2), double);
TYPE(hypot(1.f, 2.f), float);
TYPE(fdim(1.f, 2.L), long double);
TYPE(fmin(42, 1.f), double);
TYPE(fmax(42.L, 1.f), long double);
TYPE(copysign(1.f, -1.f), float);
TYPE(nextafter(1.f, 1.L), long double);
TYPE(nexttoward(1.f, 2.L), float);
TYPE(nexttoward(1, 2.L), double);
TYPE(conj(1), double complex);
TYPE(conj(1.f), float complex);
TYPE(creal(I), float);
TYPE(cimag(1.L + I), long double);
#endif
static int calls;
static float complex number(void) {
    calls++;
    return 3.f + 4.f * I;
}
static int close_to(long double a, long double b) {
    return fabsl(a - b) <= 4 * LDBL_EPSILON * fabsl(b);
}

int main(void) {
    float complex z = sqrt(number());
    if (calls != 1 || creal(z) != 2 || cimag(z) != 1)
        return 1;
    if (fabs(number()) != 5 || calls != 2)
        return 2;
    if (cimag(conj(number())) != -4 || calls != 3)
        return 3;
    int a = 3;
    float b = 4;
    if (hypot(a++, b++) != 5 || a != 4 || b != 5)
        return 4;
    if (nexttoward(1.f, 1 + LDBL_EPSILON) != 1 + FLT_EPSILON)
        return 5;
    if (fmin(1.f, 2.L) != 1 || fmax(2, 3.L) != 3 || fdim(7.f, 2.f) != 5 || copysign(3.f, -2) != -3)
        return 6;
    double (*ordinary)(double) = (sqrt);
    if (ordinary(9) != 3 || (fabs)(-42) != 42)
        return 7;
    double complex s = sqrt(PAIR(-4.0, -0.0));
    if (creal(s) != 0 || signbit(creal(s)) || cimag(s) != -2)
        return 8;
    s = sqrt(PAIR(-4.0, 0.0));
    if (creal(s) != 0 || signbit(creal(s)) || cimag(s) != 2)
        return 9;
    s = sqrt(PAIR(-0.0, -0.0));
    if (creal(s) != 0 || signbit(creal(s)) || cimag(s) != 0 || !signbit(cimag(s)))
        return 10;
    s = sqrt(PAIR(4.0, -0.0));
    if (creal(s) != 2 || cimag(s) != 0 || !signbit(cimag(s)))
        return 11;
    s = sqrt(PAIR(-(double)INFINITY, -3.0));
    if (creal(s) != 0 || cimag(s) != -INFINITY)
        return 12;
    s = sqrt(PAIR((double)NAN, -(double)INFINITY));
    if (creal(s) != INFINITY || cimag(s) != -INFINITY)
        return 13;
    s = sqrt(PAIR(1.0, (double)NAN));
    if (!isnan(creal(s)) || !isnan(cimag(s)))
        return 14;
    s = sqrt(PAIR(0x1p1000, 0x1p-300));
    // 2 * real * imag = 2^-300, so the smaller component rounds to
    // 2^-801. Some system libraries lose it during normalization.
    if (creal(s) != 0x1p500)
        return 15;
#ifdef REPORT_COMPONENT
    printf("%a\n", cimag(s));
#else
    if (cimag(s) != 0x1p-801)
        return 15;
#endif
    const long double scales[] = {
        1.L,         0x1p-1000L,  0x1p1000L,
#if LDBL_MANT_DIG == 64
        0x1p-16444L, 0x1p-16382L, 0x1p16380L,
#endif
    };
    for (unsigned i = 0; i < sizeof scales / sizeof scales[0]; i++) {
        long double m = scales[i], t = sqrtl(m);
        for (int sign = -1; sign <= 1; sign += 2) {
            long double complex v = sqrt(PAIR(3 * m, 4 * sign * m));
            if (!close_to(creal(v), 2 * t) || !close_to(cimag(v), sign * t))
                return 16;
            v = sqrt(PAIR(-3 * m, 4 * sign * m));
            if (!close_to(creal(v), t) || !close_to(cimag(v), 2 * sign * t))
                return 17;
        }
    }
    long double complex v = sqrt(PAIR(LDBL_MAX, -LDBL_MAX));
    return isfinite(creal(v)) && isfinite(cimag(v)) && creal(v) > 0 && cimag(v) < 0 ? 0 : 18;
}
