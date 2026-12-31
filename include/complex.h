#ifndef _IRON_COMPLEX
#define _IRON_COMPLEX
#define complex _Complex
#if __STDC_VERSION__ >= 201112L
#define CMPLX(x, y) __iron_complex((double)(x), (double)(y))
#define CMPLXF(x, y) __iron_complex((float)(x), (float)(y))
#define CMPLXL(x, y) __iron_complex((long double)(x), (long double)(y))
#endif
float crealf(float _Complex);
double creal(double _Complex);
long double creall(long double _Complex);
float cimagf(float _Complex);
double cimag(double _Complex);
long double cimagl(long double _Complex);
float _Complex conjf(float _Complex);
double _Complex conj(double _Complex);
long double _Complex conjl(long double _Complex);
float cargf(float _Complex);
double carg(double _Complex);
long double cargl(long double _Complex);
float _Complex cprojf(float _Complex);
double _Complex cproj(double _Complex);
long double _Complex cprojl(long double _Complex);
float cabsf(float _Complex);
double cabs(double _Complex);
long double cabsl(long double _Complex);
float _Complex csqrtf(float _Complex);
double _Complex csqrt(double _Complex);
long double _Complex csqrtl(long double _Complex);
#define _Complex_I __iron_complex(0.0f, 1.0f)
#define I _Complex_I
#define creal(z) __iron_real((double _Complex)(z))
#define cimag(z) __iron_imag((double _Complex)(z))
#define conj(z) __iron_conj((double _Complex)(z))
#define crealf(z) __iron_real((float _Complex)(z))
#define cimagf(z) __iron_imag((float _Complex)(z))
#define conjf(z) __iron_conj((float _Complex)(z))
#define creall(z) __iron_real((long double _Complex)(z))
#define cimagl(z) __iron_imag((long double _Complex)(z))
#define conjl(z) __iron_conj((long double _Complex)(z))
#endif
