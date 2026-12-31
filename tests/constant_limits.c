#include <limits.h>

_Static_assert((int)3.75 == 3 && (unsigned)1.5f == 1, "immediate casts");
_Static_assert((long)3.25L == 3, "extended literal");
_Static_assert(sizeof(1.0 + 2.0) == sizeof(double), "unevaluated real computation");
_Static_assert(_Generic(2.5, double: 1, default: 0), "unevaluated control");
enum { FROM_LITERAL = (int)4.5 };
static int cells[FROM_LITERAL] = {[(int)1.25] = 42};

_Static_assert(INT_MIN + INT_MAX == -1, "opposite signs");
_Static_assert(INT_MIN - INT_MIN == 0, "subtract minimum");
_Static_assert(LONG_MAX + LONG_MIN == -1, "wide sum");
_Static_assert(LONG_MIN * 1L == LONG_MIN, "wide negative limit");
_Static_assert(-2L * (1L << 62) == LONG_MIN, "exact negative product");
_Static_assert(0L * LONG_MIN == 0, "zero product");
_Static_assert(LLONG_MIN / 2 == -(1LL << 62), "wide quotient");
_Static_assert(INT_MIN % 3 == -2, "negative remainder");
_Static_assert(UINT_MAX + 1U == 0 && ULONG_MAX + 1UL == 0, "unsigned wrap");
_Static_assert((1U << 31L) == 0x80000000U, "unsigned high bit");
_Static_assert((1UL << 63U) == 0x8000000000000000UL, "wide unsigned high bit");
_Static_assert((ULONG_MAX >> 63U) == 1, "wide shift");
_Static_assert((unsigned char)257 == 1, "explicit narrowing");
_Static_assert(1 || (INT_MAX + 1), "short circuit");
_Static_assert((0 && (LONG_MIN / -1)) == 0, "short circuit");
_Static_assert((0 ? 1 << 40 : 42) == 42, "unselected operand");
_Static_assert(sizeof(INT_MIN / -1) == sizeof(int), "unevaluated operand");
#if (2147483647 + 1 != 2147483648) || (0xffffffffffffffffULL + 1 != 0)
#error preprocessor integer width
#endif
// Truncate first, then check whether the integer part is representable.
static const signed char low = (signed char)-128.875f;
static const unsigned char high = (unsigned char)255.75;
static const unsigned short zero = (unsigned short)-0.999999999999999999L;
static const int lower = (int)-2147483648.5;
static const unsigned upper = (unsigned)4294967295.75;
static const long bottom = (long)-0x1p63;
static const unsigned long top = (unsigned long)0x1.fffffffffffffffep63L;
static const _Bool truth = (_Bool)0x1p100;
int main(void) {
    if (low != SCHAR_MIN || high != UCHAR_MAX || zero || !truth)
        return 1;
    if (lower != INT_MIN || upper != UINT_MAX || bottom != LONG_MIN || top != ULONG_MAX)
        return 2;
    if (cells[1] != 42)
        return 3;
    volatile int x = -8;
    volatile unsigned long shift = 2;
    x >>= shift;
    return x == -2 ? 0 : 1;
}
