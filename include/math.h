#ifndef _IRON_MATH
#define _IRON_MATH
#define HUGE_VAL (__builtin_huge_val())
#define HUGE_VALF (__builtin_huge_valf())
#define HUGE_VALL ((long double)HUGE_VAL)
#define NAN (__iron_nan_f())
#define INFINITY HUGE_VALF
#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
#define FP_ILOGB0 (-2147483647-1)
#define FP_ILOGBNAN (-2147483647-1)
#if __STDC_VERSION__ >= 201112L
#define __iron_generic _Generic
#endif

// Bits 0..2 hold the category, bit 3 the sign. Read integer fields to
// preserve signed zero and the original precision of subnormal values.
static inline int __iron_class_f(float __x) {
    union {
        float __f;
        unsigned __bits;
    } __u;
    __u.__f = __x;
    unsigned __a = __u.__bits & 0x7fffffffU;
    int __class = __a > 0x7f800000U    ? FP_NAN
                  : __a == 0x7f800000U ? FP_INFINITE
                  : !__a               ? FP_ZERO
                  : __a < 0x800000U    ? FP_SUBNORMAL
                                       : FP_NORMAL;
    return __class | ((__u.__bits >> 31) << 3);
}
static inline int __iron_class_d(double __x) {
    union {
        double __d;
        unsigned long __bits;
    } __u;
    __u.__d = __x;
    unsigned long __a = __u.__bits & 0x7fffffffffffffffUL;
    int __class = __a > 0x7ff0000000000000UL    ? FP_NAN
                  : __a == 0x7ff0000000000000UL ? FP_INFINITE
                  : !__a                        ? FP_ZERO
                  : __a < 0x10000000000000UL    ? FP_SUBNORMAL
                                                : FP_NORMAL;
    return __class | ((__u.__bits >> 63) << 3);
}
static inline int __iron_class_ld(long double __x) {
#ifdef __LONG_DOUBLE_64__
    return __iron_class_d(__x);
#else
    union {
        long double __ld;
        struct {
            unsigned long __sig;
            unsigned short __se;
        } __bits;
    } __u;
    __u.__ld = __x;
    int __e = __u.__bits.__se & 0x7fff;
    unsigned long __sig = __u.__bits.__sig;
    int __class = __e == 0x7fff          ? (__sig == 0x8000000000000000UL ? FP_INFINITE : FP_NAN)
                  : __e || (__sig >> 63) ? FP_NORMAL
                  : __sig                ? FP_SUBNORMAL
                                         : FP_ZERO;
    return __class | ((__u.__bits.__se >> 15) << 3);
#endif
}
#define __iron_class(x)                                                                            \
    __iron_generic((x), float : __iron_class_f, double : __iron_class_d,                           \
                   long double : __iron_class_ld)(x)
#define fpclassify(x) (__iron_class(x) & 7)
#define signbit(x) (__iron_class(x) >> 3)
#define isfinite(x) (fpclassify(x) >= FP_ZERO)
#define isinf(x) (fpclassify(x) == FP_INFINITE)
#define isnan(x) (fpclassify(x) == FP_NAN)
#define isnormal(x) (fpclassify(x) == FP_NORMAL)
// The usual arithmetic conversions select the operand precision. The
// controlling expression in _Generic is unevaluated.
static inline int __iron_cmp_f(float __a, float __b) {
    if (isnan(__a) || isnan(__b))
        return 2;
    return (__a > __b) - (__a < __b);
}
static inline int __iron_cmp_d(double __a, double __b) {
    if (isnan(__a) || isnan(__b))
        return 2;
    return (__a > __b) - (__a < __b);
}
static inline int __iron_cmp_ld(long double __a, long double __b) {
    if (isnan(__a) || isnan(__b))
        return 2;
    return (__a > __b) - (__a < __b);
}
#define __iron_cmp(x, y)                                                                           \
    __iron_generic(((x) + (y)), float : __iron_cmp_f, double : __iron_cmp_d,                       \
                   long double : __iron_cmp_ld)((x), (y))
#define isgreater(x, y) (__iron_cmp(x, y) == 1)
#define isgreaterequal(x, y) ((unsigned)__iron_cmp(x, y) <= 1)
#define isless(x, y) (__iron_cmp(x, y) == -1)
#define islessequal(x, y) (__iron_cmp(x, y) <= 0)
#define islessgreater(x, y) ((__iron_cmp(x, y) & 1) != 0)
#define isunordered(x, y) (__iron_cmp(x, y) == 2)
double floor(double);
double ceil(double);
double trunc(double);
double round(double);
double fabs(double);
double fmod(double, double);
double pow(double, double);
float sqrtf(float);
double sqrt(double);
long double sqrtl(long double);
float hypotf(float, float);
double hypot(double, double);
long double hypotl(long double, long double);
float frexpf(float, int *);
double frexp(double, int *);
long double frexpl(long double, int *);
float ldexpf(float, int);
double ldexp(double, int);
long double ldexpl(long double, int);
float scalbnf(float, int);
double scalbn(double, int);
long double scalbnl(long double, int);
float scalblnf(float, long);
double scalbln(double, long);
long double scalblnl(long double, long);
int ilogbf(float);
int ilogb(double);
int ilogbl(long double);
float logbf(float);
double logb(double);
long double logbl(long double);
double modf(double, double *);
double exp(double);
double expm1(double);
double log1p(double);
double log(double);
double log2(double);
double log10(double);
double cos(double);
double sin(double);
double tan(double);
double asin(double);
double acos(double);
float atanf(float);
double atan(double);
long double atanl(long double);
float atan2f(float, float);
double atan2(double, double);
long double atan2l(long double, long double);
double sinh(double);
double cosh(double);
double tanh(double);
double asinh(double);
double acosh(double);
double atanh(double);
double copysign(double, double);
float copysignf(float, float);
long double copysignl(long double, long double);
float fabsf(float);
long double fabsl(long double);
float nextafterf(float, float);
double nextafter(double, double);
long double nextafterl(long double, long double);
float nexttowardf(float, long double);
double nexttoward(double, long double);
long double nexttowardl(long double, long double);
float fminf(float, float);
double fmin(double, double);
long double fminl(long double, long double);
float fmaxf(float, float);
double fmax(double, double);
long double fmaxl(long double, long double);
float fdimf(float, float);
double fdim(double, double);
long double fdiml(long double, long double);
#endif
