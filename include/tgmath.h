#ifndef _IRON_TGMATH
#define _IRON_TGMATH
#include <math.h>
#include <complex.h>

// Type-generic math counts every integer as a double before combining
// argument ranks. The operands here are never evaluated.
#define __iron_rank(x)                                                                             \
    __iron_generic((x), float : 0.0f, long double : 0.0L, float _Complex : (float _Complex)0,      \
                   double _Complex : (double _Complex)0,                                           \
                   long double _Complex : (long double _Complex)0, default : 0.0)
#define __iron_real_fn(t, fn) __iron_generic((t), float : fn##f, double : fn, long double : fn##l)
#define __iron_pair(fn, x, y) __iron_real_fn(__iron_rank(x) + __iron_rank(y), fn)((x), (y))
#define __iron_both(fn, cf, x)                                                                     \
    __iron_generic(__iron_rank(x), float : fn##f, double : fn, long double : fn##l,                \
                   float _Complex : cf##f, double _Complex : cf, long double _Complex : cf##l)(x)
#define sqrt(x) __iron_both(sqrt, csqrt, x)
#define fabs(x) __iron_both(fabs, cabs, x)
#define frexp(x, y) __iron_real_fn(__iron_rank(x), frexp)((x), (y))
#define ldexp(x, y) __iron_real_fn(__iron_rank(x), ldexp)((x), (y))
#define scalbn(x, y) __iron_real_fn(__iron_rank(x), scalbn)((x), (y))
#define scalbln(x, y) __iron_real_fn(__iron_rank(x), scalbln)((x), (y))
#define ilogb(x) __iron_real_fn(__iron_rank(x), ilogb)(x)
#define logb(x) __iron_real_fn(__iron_rank(x), logb)(x)
#define atan2(x, y) __iron_pair(atan2, x, y)
#define hypot(x, y) __iron_pair(hypot, x, y)
#define fmin(x, y) __iron_pair(fmin, x, y)
#define fmax(x, y) __iron_pair(fmax, x, y)
#define fdim(x, y) __iron_pair(fdim, x, y)
#define copysign(x, y) __iron_pair(copysign, x, y)
#define nextafter(x, y) __iron_pair(nextafter, x, y)
// nexttoward's direction always has long double type.
#define nexttoward(x, y) __iron_real_fn(__iron_rank(x), nexttoward)((x), (y))

#define __iron_complex_fn(fn, x)                                                                   \
    __iron_generic((x), float : fn##f, float _Complex : fn##f, long double : fn##l,                \
                   long double _Complex : fn##l, default : fn)(x)
#define carg(x) __iron_complex_fn(carg, x)
#define cproj(x) __iron_complex_fn(cproj, x)

// Preserve the constant-expression forms supplied by complex.h.
#undef creal
#undef cimag
#undef conj
#define __iron_project(op, x)                                                                      \
    __iron_generic((x), float : op((float _Complex)(x)), float _Complex : op((float _Complex)(x)), \
                   long double : op((long double _Complex)(x)),                                    \
                   long double _Complex : op((long double _Complex)(x)),                           \
                   default : op((double _Complex)(x)))
#define creal(x) __iron_project(__iron_real, x)
#define cimag(x) __iron_project(__iron_imag, x)
#define conj(x) __iron_project(__iron_conj, x)
#endif
