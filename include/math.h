#ifndef _IRON_MATH
#define _IRON_MATH
#define HUGE_VAL (__builtin_huge_val())
double floor(double);
double ceil(double);
double trunc(double);
double round(double);
double fabs(double);
double fmod(double, double);
double pow(double, double);
double sqrt(double);
double frexp(double, int *);
double ldexp(double, int);
double modf(double, double *);
double exp(double);
double log(double);
double log2(double);
double log10(double);
double cos(double);
double sin(double);
double tan(double);
double asin(double);
double acos(double);
double atan(double);
double atan2(double, double);
double sinh(double);
double cosh(double);
double tanh(double);
double copysign(double, double);
#endif
