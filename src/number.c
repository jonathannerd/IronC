#include "iron.h"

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
            fail("literal arithmetic limit");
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
                             Token *t) {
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
    if (binary > bias)
        error(t, "floating literal out of range");
    int exponent = binary + bias - 1, count = 1 + fraction;
    if (exponent < 0) {
        count += exponent;
        exponent = 0;
    }
    if (count < 0)
        return 0;
    unsigned long value = 0;
    for (int j = 0; j < count; j++) {
        value <<= 1;
        if (compare(a, b) >= 0) {
            subtract(a, b);
            value++;
        }
        multiply(a, 2, 0);
    }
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
            error(t, "floating literal out of range");
        return value;
    }
    value += (unsigned long)exponent << fraction;
    if ((value >> fraction) > (unsigned)(bias * 2))
        error(t, "floating literal out of range");
    return value;
}
long floating_literal(Token *t, int *format, int *se) {
    *se = 0;
    char suffix = tolower((unsigned char)t->s[strlen(t->s) - 1]);
    *format = suffix == 'l' ? 2 : suffix == 'f';
    int ext = *format == 2 && !long_double64;
    char *p = t->s;
    int hex = p[0] == '0' && (p[1] == 'x' || p[1] == 'X');
    if (hex)
        p += 2;
    Big a = {0}, b = {0};
    multiply(&b, 1, 1);
    int dot = 0, any = 0, digits = 0, sticky = 0, power = 0;
    for (;;) {
        if (*p == '.' && !dot) {
            dot = 1;
            p++;
            continue;
        }
        if (!(hex ? isxdigit((unsigned char)*p) : isdigit((unsigned char)*p)))
            break;
        int d = *p <= '9' ? *p - '0' : tolower(*p) - 'a' + 10;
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
        error(t, "expected digits in floating literal");
    if (hex)
        power *= 4;
    if (tolower((unsigned char)*p) == (hex ? 'p' : 'e')) {
        p++;
        int neg = *p == '-';
        if (*p == '+' || neg)
            p++;
        if (!isdigit((unsigned char)*p))
            error(t, "expected exponent");
        int exp = 0;
        while (isdigit((unsigned char)*p)) {
            if (exp < 100000000)
                exp = exp * 10 + (*p - '0');
            p++;
        }
        power += neg ? -exp : exp;
    } else if (hex)
        error(t, "hexadecimal floating literal requires exponent");
    if (*format && *p && tolower((unsigned char)*p) == suffix)
        p++;
    if (*p)
        error(t, "invalid floating suffix");
    if (!digits)
        return 0;
    if (!hex) {
        if (digits + power > (ext ? 4933 : 309))
            error(t, "floating literal out of range");
        if (digits + power < (ext ? -4950 : -323))
            return 0;
        for (int j = 0; j < power; j++)
            multiply(&a, 5, 0);
        for (int j = 0; j > power; j--)
            multiply(&b, 5, 0);
    }
    return rounded(&a, &b, power, sticky, *format == 1, ext ? se : NULL, t);
}
