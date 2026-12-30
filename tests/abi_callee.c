#include "abi.h"
#include <stdarg.h>
Mixed adjust(Mixed p, double scale, int inc) {
    p.d *= scale;
    p.i += inc;
    return p;
}
Vec vector(Vec v, float scale) {
    v.a += scale;
    v.b -= scale;
    v.c *= 2.0;
    return v;
}
Triple big(Triple v, int k) {
    v.x += k;
    v.y -= k;
    v.z *= k;
    return v;
}
Two reverse(Two v) {
    Two result = {v.b, v.a};
    return result;
}
double sum(int n, ...) {
    va_list ap;
    va_start(ap, n);
    double total = 0.0;
    for (int i = 0; i < n; i++) {
        int m = va_arg(ap, int);
        total += m * va_arg(ap, double);
    }
    va_end(ap);
    return total;
}
long overflow(long a, long b, long c, long d, long e, Two v, long k) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + v.a - v.b + k;
}
double sse(double a, double b, double c, double d, double e, double f, double g, double h,
           double i) {
    return a - b + c - d + e - f + g - h + i;
}
Flags flip(Flags f) {
    f.a++;
    f.b -= 2;
    f.c ^= 63;
    return f;
}
int records(int count, ...) {
    va_list ap, copy;
    va_start(ap, count);
    va_copy(copy, ap);
    int total = 0;
    for (int i = 0; i < count; i++) {
        Mixed v = va_arg(ap, Mixed);
        total += v.i + (int)v.d;
    }
    double x = va_arg(ap, double);
    Triple t = va_arg(ap, Triple);
    Mixed first = va_arg(copy, Mixed);
    va_end(copy);
    va_end(ap);
    return total + (int)x + t.x + t.z + first.i;
}
Entry change(Entry v) {
    v.lo += v.hi;
    v.value += v.hi;
    return v;
}
long grid_sum(int rows, int cols, int data[static restrict rows][cols]) {
    long result = sizeof data[0];
    for (int i = 0; i < rows; ++i)
        for (int j = 0; j < cols; ++j)
            result += data[i][j] * (i + 1);
    data[rows - 1][cols - 1] += 3;
    return result;
}
long double wide(int a, int b, int c, int d, int e, int f, int g, long double x, int h,
                 long double y) {
    return (x - y) * (a + b + c + d + e + f + g - h);
}
long double varied(int n, ...) {
    va_list list;
    va_start(list, n);
    long double value = 0;
    for (int i = 0; i < n; i++) {
        int k = va_arg(list, int);
        long double x = va_arg(list, long double);
        double y = va_arg(list, double);
        value += k * x + y;
    }
    va_end(list);
    return value;
}
Wrapped wrap(Wrapped v) {
    v.x += 0x1p-63L;
    return v;
}
Overlay overlay(Overlay v) {
    v.x *= -4.0L;
    return v;
}
PairOverlay pair_overlay(PairOverlay v) {
    v.words[0] -= v.words[1];
    return v;
}
float _Complex complex_narrow(double _Complex x, float _Complex y) {
    return x - y;
}
double _Complex complex_sum(int n, ...) {
    va_list ap;
    va_start(ap, n);
    double _Complex z = 0;
    for (int i = 0; i < n; i++) {
        float _Complex a = va_arg(ap, float _Complex);
        double _Complex b = va_arg(ap, double _Complex);
        z += a + b;
    }
    va_end(ap);
    return z;
}
long double _Complex complex_wide(long double _Complex z, int n, ...) {
    va_list ap;
    va_start(ap, n);
    for (int i = 0; i < n; i++)
        z = va_arg(ap, long double _Complex) - z;
    va_end(ap);
    return z;
}
WideComplex wrapped_complex(WideComplex x) {
    x.z = -x.z;
    return x;
}
int \u53d8\u91cf = 37;
int π(int λ) {
    return 变量 + λ;
}
extern int shared_increment(int);
int (*get_increment(void))(int) {
    return shared_increment;
}
#include <stdatomic.h>
AtomPair change_pair(_Atomic(AtomPair) *shared, AtomPair next) {
    return atomic_exchange(shared, next);
}

BitPair alter_bits(BitPair value) {
    value.a ^= 7;
    value.b -= 11;
    value.c += 100;
    value.d++;
    value.z *= 2;
    return value;
}
BitStack alter_stack(BitStack value) {
    value.a += 42;
    value.b ^= 0xff00ff00ff00ff00ULL;
    value.c--;
    return value;
}
