#include "iron.h"

// x87 constants. Keep a normalized 64-bit significand, including
// for subnormals, and an unbiased exponent. No host long double required.
typedef unsigned long Word;
typedef struct {
    Word sig;
    int exp, sign;
} Real80;
#define HIGH (1UL << 63)
#define SPECIAL 16384 // Exponent 0x7fff. The explicit integer bit remains set.

static Real80 normalized(Word bits, int exp, int sign) {
    if (!bits)
        exp = 0;
    while (bits && !(bits & HIGH)) {
        bits <<= 1;
        exp--;
    }
    Real80 r = {bits, exp, sign};
    return r;
}
static int magnitude(Real80 x, Real80 y) {
    if (x.sig && y.sig && x.exp != y.exp)
        return x.exp > y.exp ? 1 : -1;
    return (x.sig > y.sig) - (x.sig < y.sig);
}
// Shift a significand right. The low word preserves the guard bit and
// whether any subsequent bit is nonzero. Never shift by the word size.
static Word shift(Word v, int count, Word *low) {
    if (!count) {
        *low = 0;
        return v;
    }
    if (count < 64) {
        *low = v << (64 - count);
        return v >> count;
    }
    *low = count == 64 ? v : v != 0;
    return 0;
}
static Word increment(Word hi, Word lo) {
    return lo > HIGH || (lo == HIGH && (hi & 1));
}
static Real80 rounded(Token *at, Word hi, Word lo, int exp, int sign) {
    if (!hi && !lo)
        return normalized(0, 0, sign);
    while (!(hi & HIGH)) {
        hi = (hi << 1) | (lo >> 63);
        lo <<= 1;
        exp--;
    }
    if (exp < -16382) {
        int sticky = lo != 0;
        hi = shift(hi, -16382 - exp, &lo);
        lo |= sticky;
        exp = -16382;
    }
    if (increment(hi, lo) && !++hi) {
        hi = HIGH;
        exp++;
    }
    if (exp > 16383)
        error(at, "extended constant out of range");
    return normalized(hi, exp, sign);
}
static Real80 add(Token *at, Real80 x, Real80 y) {
    if (magnitude(x, y) < 0) {
        Real80 temp = x;
        x = y;
        y = temp;
    }
    if (!y.sig) {
        if (!x.sig)
            x.sign &= y.sign;
        return x;
    }
    Word lo;
    Word hi = shift(y.sig, x.exp - y.exp, &lo);
    if (x.sign != y.sign) {
        hi = x.sig - hi - (lo != 0);
        return rounded(at, hi, 0UL - lo, x.exp, hi || lo ? x.sign : 0);
    }
    hi += x.sig;
    if (hi < x.sig) {
        lo = (hi << 63) | (lo >> 1) | (lo & 1);
        hi = (hi >> 1) | HIGH;
        x.exp++;
    }
    return rounded(at, hi, lo, x.exp, x.sign);
}
static Real80 product(Token *at, Real80 x, Real80 y) {
    // Exact 128-bit product using four 32-bit partial products.
    Word a = x.sig >> 32, b = (unsigned)x.sig, c = y.sig >> 32, d = (unsigned)y.sig;
    Word lower = b * d;
    Word cross = (lower >> 32) + (unsigned)(a * d) + (unsigned)(b * c);
    Word hi = a * c + (a * d >> 32) + (b * c >> 32) + (cross >> 32);
    Word lo = (cross << 32) | (unsigned)lower;
    return rounded(at, hi, lo, x.exp + y.exp + 1, x.sign ^ y.sign);
}
static Real80 quotient(Token *at, Real80 x, Real80 y) {
    if (!y.sig)
        error(at, "division by zero in extended constant");
    if (!x.sig)
        return normalized(0, 0, x.sign ^ y.sign);
    int exp = x.exp - y.exp;
    Word d = y.sig, r = x.sig;
    if (r < d) {
        exp--;
        r <<= 1;
    }
    r -= d;
    Word hi = 1;
    for (int j = 1; j < 64; j++) {
        int carry = r >> 63;
        r <<= 1;
        hi <<= 1;
        if (carry || r >= d) {
            r -= d;
            hi++;
        }
    }
    Word lo = r >= d - r ? HIGH | (r != d - r) : r != 0;
    return rounded(at, hi, lo, exp, x.sign ^ y.sign);
}
static Real80 widen(Node *x) {
    Word v = constant_expr(x);
    if (x->type->kind == INT) {
        int sign = !x->type->uns && (v & HIGH);
        return normalized(sign ? 0UL - v : v, 63, sign);
    }
    if (x->type->kind != REAL)
        error(x->at, "invalid extended constant");
    int fraction = x->type->size == 4 ? 23 : 52;
    int bias = fraction == 23 ? 127 : 1023;
    int sign = (v >> (x->type->size * 8 - 1)) & 1;
    int exp = (v >> fraction) & (2 * bias + 1);
    Word sig = v & ((1UL << fraction) - 1);
    if (exp == 2 * bias + 1)
        return normalized(HIGH | (sig << (63 - fraction)), SPECIAL, sign);
    if (exp)
        sig |= 1UL << fraction;
    return normalized(sig, (exp ? exp : 1) - bias + 63 - fraction, sign);
}
static int unordered80(Real80 a) {
    return a.exp == SPECIAL && a.sig != HIGH;
}
// This path is separate from finite rounding and overflow diagnostics.
// Use the target quiet NaN representation for indeterminate operations.
static Real80 nonfinite(Node *x, Real80 a, Real80 b) {
    Real80 nan = {HIGH | (HIGH >> 1), SPECIAL, 0};
    if (unordered80(a) || unordered80(b))
        return nan;
    if (x->op == '+' || x->op == '-') {
        b.sign ^= x->op == '-';
        if (a.exp == SPECIAL && b.exp == SPECIAL && a.sign != b.sign)
            return nan;
        return a.exp == SPECIAL ? a : b;
    }
    int sign = a.sign ^ b.sign;
    if (x->op == '/') {
        if (!b.sig)
            error(x->at, "division by zero in extended constant");
        if (b.exp == SPECIAL)
            return a.exp == SPECIAL ? nan : normalized(0, 0, sign);
    } else if (!a.sig || !b.sig)
        return nan;
    return normalized(HIGH, SPECIAL, sign);
}
static Real80 evaluate80(Node *x) {
    if (!extended(x->type))
        return widen(x);
    if (x->op == NUM)
        return normalized(x->val, (x->exponent ? x->exponent : 1) - 16383, 0);
    if (x->op == COND)
        return evaluate80(constant_truth(x->a) ? x->b : x->c);
    if (x->op == REAL_PART || x->op == IMAG_PART)
        return evaluate80(constant_real_part(x));
    if (x->op == CAST)
        return evaluate80(x->a->type->is_complex ? constant_real_part(x->a) : x->a);
    if (x->op == FNEG) {
        Real80 r = evaluate80(x->a);
        r.sign ^= 1;
        return r;
    }
    if (x->op == DIV_SCALE) {
        Real80 a = evaluate80(x->a), b = evaluate80(x->b);
        int e = a.sig ? a.exp : -16383;
        if (b.sig && b.exp > e)
            e = b.exp;
        if (e < -16383)
            e = -16383;
        if (e > 16382)
            e = 16382;
        return normalized(HIGH, -e, 0);
    }
    if (!x->a || !x->b || x->op >= 256 || !strchr("+-*/", x->op))
        error(x->at, "expected extended constant expression");
    Real80 a = evaluate80(x->a), b = evaluate80(x->b);
    if (a.exp == SPECIAL || b.exp == SPECIAL)
        return nonfinite(x, a, b);
    if (x->op == '*')
        return product(x->at, a, b);
    if (x->op == '/')
        return quotient(x->at, a, b);
    if (x->op == '-')
        b.sign ^= 1;
    return add(x->at, a, b);
}
void store_extended(Node *x, char *p) {
    Real80 r = evaluate80(x);
    int exp = r.sig ? r.exp + 16383 : 0;
    if (exp <= 0 && r.sig) {
        r.sig >>= 1 - exp;
        exp = 0;
    }
    exp |= r.sign << 15;
    memcpy(p, &r.sig, 8);
    memcpy(p + 8, &exp, 2);
    memset(p + 10, 0, 6);
}
int constant_truth(Node *x) {
    if (extended(x->type))
        return evaluate80(x).sig != 0;
    Word bits = constant_expr(x);
    if (x->type->kind == REAL)
        bits &= x->type->size == 4 ? 0x7fffffffUL : HIGH - 1;
    return bits != 0;
}
static Word narrow_real(Node *x, Real80 a) {
    int fraction = x->type->size == 4 ? 23 : 52;
    int bias = fraction == 23 ? 127 : 1023;
    Word sign = (Word)a.sign << (x->type->size * 8 - 1);
    if (!a.sig)
        return sign;
    if (a.exp == SPECIAL)
        return sign | ((Word)(2 * bias + 1) << fraction) |
               (unordered80(a) ? 1UL << (fraction - 1) : 0);
    int n = 63 - fraction;
    int exp = a.exp + bias - 1;
    if (exp < 0) {
        n -= exp;
        exp = 0;
    }
    Word lo, hi = shift(a.sig, n, &lo);
    hi += increment(hi, lo);
    Word bits = ((Word)exp << fraction) + hi;
    if ((bits >> fraction) > 2u * bias)
        error(x->at, "floating constant out of range");
    return sign | bits;
}
long extended_operand(Node *x) {
    Real80 a = evaluate80(x->a);
    if (x->op == CAST) {
        Type *t = x->type;
        if (t->kind == REAL)
            return narrow_real(x, a);
        if (t->boolean)
            return a.sig != 0;
        if (t->kind != INT || a.exp >= 64)
            error(x->at, "invalid extended conversion");
        Word v = a.exp < 0 ? 0 : a.sig >> (63 - a.exp);
        Word limit = 1UL << (8 * t->size - 1);
        if (t->uns ? (v > limit * 2 - 1 || (a.sign && v)) : v > limit - 1 + a.sign)
            error(x->at, "integer constant out of range");
        return normalize(t, a.sign ? 0UL - v : v);
    }
    if (!x->b)
        error(x->at, "invalid extended expression");
    Real80 b = evaluate80(x->b);
    if (unordered80(a) || unordered80(b))
        return x->op == NE;
    int order = magnitude(a, b);
    if (a.sign != b.sign && (a.sig || b.sig))
        order = a.sign ? -1 : 1;
    else if (a.sign)
        order = -order;
    if (x->op == EQ)
        return order == 0;
    if (x->op == NE)
        return order != 0;
    if (x->op == LE)
        return order <= 0;
    if (x->op == GE)
        return order >= 0;
    if (x->op == '<')
        return order < 0;
    if (x->op == '>')
        return order > 0;
    error(x->at, "invalid extended constant expression");
    return 0;
}
