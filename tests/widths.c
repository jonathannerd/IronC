#include <stdint.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define LIMITS(t, u, lo, hi, max)                                                                  \
    _Static_assert((t)(lo) == (lo) && (t)(hi) == (hi) && (u) - 1 == (max), "limits");              \
    _Static_assert((lo) == -(hi) - 1 && (u)((u)(hi) * 2u + 1u) == (max), "range")
#define FAMILY(n)                                                                                  \
    LIMITS(int##n##_t, uint##n##_t, INT##n##_MIN, INT##n##_MAX, UINT##n##_MAX);                    \
    LIMITS(int_least##n##_t, uint_least##n##_t, INT_LEAST##n##_MIN, INT_LEAST##n##_MAX,            \
           UINT_LEAST##n##_MAX);                                                                   \
    LIMITS(int_fast##n##_t, uint_fast##n##_t, INT_FAST##n##_MIN, INT_FAST##n##_MAX,                \
           UINT_FAST##n##_MAX)
FAMILY(8);
FAMILY(16);
FAMILY(32);
FAMILY(64);
LIMITS(intptr_t, uintptr_t, INTPTR_MIN, INTPTR_MAX, UINTPTR_MAX);
LIMITS(intmax_t, uintmax_t, INTMAX_MIN, INTMAX_MAX, UINTMAX_MAX);
_Static_assert(sizeof(ptrdiff_t) == 8 && PTRDIFF_MAX == INT64_MAX, "ptrdiff_t");
_Static_assert((wint_t)-1 == WEOF && (wchar_t)WCHAR_MIN == WCHAR_MIN, "wide limits");
_Static_assert(_Generic(UINT16_C(65535), int: 1, default: 0), "promoted constant");
_Static_assert(_Generic(UINTMAX_C(1), uintmax_t: 1, default: 0), "uintmax_t");
#if UINT64_C(0x8000000000000000) <= INT64_MAX || INT32_MIN + INT32_MAX != -1
#error fixed width preprocessor values
#endif
int main(void) {
    int_least16_t x = INT16_C(42);
    char text[96];
    int n = snprintf(text, sizeof text, "%" PRIdLEAST16 " %" PRIuFAST32 " %" PRIx64 " %" PRIdMAX, x,
                     (uint_fast32_t)UINT32_C(4294967295), UINT64_C(0xfedcba9876543210), INTMAX_MIN);
    if (n < 0 || (size_t)n != strlen(text) ||
        strcmp(text, "42 4294967295 fedcba9876543210 -9223372036854775808"))
        return 1;
    return (uint_least8_t)UINT8_C(255) != 255 || INT8_C(1) != 1 || INT32_C(2) != 2 ||
           INT64_C(3) != 3 || INTMAX_C(4) != 4;
}
