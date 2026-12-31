#include <assert.h>
#include <limits.h>
#include <float.h>
#include <time.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <setjmp.h>

#if __STDC_VERSION__ != EXPECT_VERSION || __STDC__ != 1
#error incorrect standard version
#endif
#if __STDC_VERSION__ == 199901L
#if defined(static_assert) || (defined(__IRONC__) && defined(__STDC_NO_THREADS__))
#error unexpected C11 macro
#endif
// C99 separates the identifier from the subsequent string token.
#define u8 "a"
#define u "b"
#define U "c"
#if defined(__IRONC__) && (defined(FLT_TRUE_MIN) || defined(LDBL_HAS_SUBNORM) || defined(TIME_UTC))
#error C11 header definition
#endif
static const char marker[] = u8"1"
                             u"2"
                             U"3";
static int language(void) {
    return sizeof marker == 7 && marker[0] == 'a' && marker[5] == '3';
}
#else
#include <stdalign.h>
#include <stdatomic.h>
#include <stdnoreturn.h>
#ifndef static_assert
#error missing static_assert
#endif
typedef unsigned Index;
typedef unsigned Index;
static_assert(DECIMAL_DIG >= 17, "decimal precision");
static_assert(FLT_HAS_SUBNORM == 1 && LDBL_HAS_SUBNORM == 1, "subnormal support");
static_assert(_Generic(1, int: 1, default: 0), "type");
static_assert(alignof(max_align_t) >= alignof(long double), "alignment");
static_assert(sizeof(u8"hi") == 3 && sizeof(u"hi") == 6 && sizeof(U"hi") == 12, "prefix");
static int language(void) {
    struct {
        union {
            int n;
            unsigned bits;
        };
    } v = {.n = 41};
    alignas(16) atomic_int a = v.n;
    return atomic_fetch_add(&a, 1) == 41 && atomic_load(&a) == 42;
}
#endif
static inline int sum(int n, const int values[restrict static n]) {
    int s = 0;
    for (int i = 0; i < n; ++i)
        s += values[i];
    return s;
}
int main(void) {
    int n = 3;
    int a[n];
    a[0] = 13;
    a[1] = 14;
    a[2] = 15;
    if (!isfinite(1.0) || isnan(1.0f) || !language() || sum(n, a) != 42)
        return 1;
    return 0;
}
