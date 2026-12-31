#include <limits.h>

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
int main(void) {
    volatile int x = -8;
    volatile unsigned long shift = 2;
    x >>= shift;
    return x == -2 ? 0 : 1;
}
