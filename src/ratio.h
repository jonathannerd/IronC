#ifndef IRON_RATIO_H
#define IRON_RATIO_H
#include <stdlib.h>
#include <stddef.h>
#include <ctype.h>

// Parse the source as an integer ratio with a separate binary exponent.
// The smallest x87 midpoint is 2^-16446. Even including 64 significand bits
// its finite decimal expansion needs fewer than 12000 significant digits.
// Discarded nonzero digits can break a tie, but cannot cross a midpoint.
enum { LIMBS = 1300 };
typedef struct {
    unsigned limb[LIMBS];
    int n;
} Big;

static void multiply(Big *a, unsigned m, unsigned add) {
    unsigned long carry = add;
    for (int j = 0; j < a->n; j++) {
        carry += (unsigned long)a->limb[j] * m;
        a->limb[j] = carry;
        carry >>= 32;
    }
    if (carry) {
        if (a->n >= LIMBS)
            abort();
        a->limb[a->n++] = carry;
    }
}
static int compare(Big *a, Big *b) {
    if (a->n != b->n)
        return a->n > b->n ? 1 : -1;
    for (int j = a->n - 1; j >= 0; j--)
        if (a->limb[j] != b->limb[j])
            return a->limb[j] > b->limb[j] ? 1 : -1;
    return 0;
}
static void subtract(Big *a, Big *b) {
    unsigned long borrow = 0;
    for (int j = 0; j < a->n; j++) {
        unsigned long d = (unsigned long)a->limb[j] - (j < b->n ? b->limb[j] : 0) - borrow;
        a->limb[j] = d;
        borrow = d >> 63;
    }
    while (a->n && !a->limb[a->n - 1])
        a->n--;
}
static unsigned long rounded(Big *a, Big *b, int binary, int sticky, int single, int *se,
                             int *range) {
    int bias = se ? 16383 : single ? 127 : 1023;
    int fraction = se ? 63 : single ? 23 : 52;
    // Restore 1 <= a/b < 2, adjusting the independent binary exponent.
    while (compare(a, b) >= 0) {
        multiply(b, 2, 0);
        binary++;
    }
    while (compare(a, b) < 0) {
        multiply(a, 2, 0);
        binary--;
    }
    if (binary > bias) {
        *range = 1;
        return 0;
    }
    int exponent = binary + bias - 1, count = 1 + fraction;
    if (exponent < 0) {
        count += exponent;
        exponent = 0;
    }
    if (count < 0) {
        *range = -1;
        return 0;
    }
    unsigned long value = 0;
    for (int j = 0; j < count; j++) {
        value <<= 1;
        if (compare(a, b) >= 0) {
            subtract(a, b);
            value++;
        }
        multiply(a, 2, 0);
    }
    if (count < 1 + fraction && (a->n || sticky))
        *range = -1;
    int halfway = compare(a, b);
    if (halfway > 0 || (halfway == 0 && (sticky || (value & 1)))) {
        value++;
        if (se && !value) {
            value = 1UL << 63;
            exponent++;
        }
    }
    if (se) {
        // The x87 encoding stores the leading bit explicitly. Rounding
        // the largest subnormal can set it, producing exponent one.
        *se = exponent + (value >> 63);
        if (*se >= 32767)
            *range = 1;
        return value;
    }
    value += (unsigned long)exponent << fraction;
    if ((value >> fraction) > (unsigned)(bias * 2))
        *range = 1;
    return value;
}
// Count code units in the original buffer. In the C locale a non-ASCII
// wide character terminates a number, even if its low byte is a digit.
static int code_unit(const void *text, size_t pos, int wide) {
    if (!wide)
        return ((const unsigned char *)text)[pos];
    int c = ((const wchar_t *)text)[pos];
    return (unsigned)c < 128 ? c : 0;
}
// Read an unsigned magnitude. The cursor stays at its original position
// when no digits match and backs up before an incomplete exponent.
// The range flag distinguishes inexact tiny values (-1) from overflow (+1).
static unsigned long parse_ratio(const void *text, size_t *cursor, int wide, int single, int *se,
                                 int *range, int *missing_exponent) {
    size_t p = *cursor;
    *range = 0;
    *missing_exponent = 0;
    if (se)
        *se = 0;
    int ext = se != NULL;
    int hex = code_unit(text, p, wide) == '0' && tolower(code_unit(text, p + 1, wide)) == 'x' &&
              (isxdigit(code_unit(text, p + 2, wide)) ||
               (code_unit(text, p + 2, wide) == '.' && isxdigit(code_unit(text, p + 3, wide))));
    if (hex)
        p += 2;
    Big a = {0}, b = {0};
    multiply(&b, 1, 1);
    int dot = 0, any = 0, digits = 0, sticky = 0;
    long power = 0;
    for (;;) {
        int c = code_unit(text, p, wide);
        if (c == '.' && !dot) {
            dot = 1;
            p++;
            continue;
        }
        if (!(hex ? isxdigit(c) : isdigit(c)))
            break;
        int d = c <= '9' ? c - '0' : tolower(c) - 'a' + 10;
        p++;
        any = 1;
        if (dot)
            power--;
        if (!digits && d == 0)
            continue;
        if (digits < (ext && !hex ? 12000 : 1100)) {
            multiply(&a, hex ? 16 : 10, d);
            digits++;
        } else {
            power++;
            if (d)
                sticky = 1;
        }
    }
    if (!any)
        return 0;
    if (hex)
        power *= 4;
    if (tolower(code_unit(text, p, wide)) == (hex ? 'p' : 'e')) {
        size_t marker = p++;
        int sign = code_unit(text, p, wide);
        int neg = sign == '-';
        if (sign == '+' || neg)
            p++;
        if (!isdigit(code_unit(text, p, wide))) {
            *missing_exponent = 1;
            p = marker;
        } else {
            long exp = 0;
            while (isdigit(code_unit(text, p, wide))) {
                if (exp < 1000000000000000L)
                    exp = exp * 10 + (code_unit(text, p, wide) - '0');
                p++;
            }
            power += neg ? -exp : exp;
        }
    } else if (hex)
        *missing_exponent = 1;
    *cursor = p;
    if (!digits)
        return 0;
    if (hex) {
        if (power > 20000 || power < -25000) {
            *range = power > 0 ? 1 : -1;
            return 0;
        }
    } else {
        if (digits + power > (ext ? 4933 : 309)) {
            *range = 1;
            return 0;
        }
        if (digits + power < (ext ? -4950 : -323)) {
            *range = -1;
            return 0;
        }
        for (int j = 0; j < power; j++)
            multiply(&a, 5, 0);
        for (int j = 0; j > power; j--)
            multiply(&b, 5, 0);
    }
    return rounded(&a, &b, (int)power, sticky, single, se, range);
}
#endif
