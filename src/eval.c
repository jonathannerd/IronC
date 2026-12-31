#include "iron.h"
// A field may use the whole 64-bit allocation unit. Start with all bits
// set so even a full-width mask never shifts by the word size.
unsigned long field_mask(Type *t) {
    return (~0UL >> (64 - t->bits)) << t->shift;
}
// Arithmetic is performed on unsigned bits, then normalized to target width.
long normalize(Type *t, unsigned long x) {
    if (t->boolean)
        return x != 0;
    if (t->size >= 8 || !t->size)
        return x;
    int bits = t->size * 8;
    unsigned long sign = 1UL << (bits - 1);
    x &= sign * 2 - 1;
    if (!t->uns && (x & sign))
        x |= 0UL - sign;
    return x;
}
int evaluate(int op, Type *from, long a, long b, long *result) {
    unsigned long x = a, y = b;
    int u = from && from->uns;
    if (op == '+')
        *result = x + y;
    else if (op == '-')
        *result = x - y;
    else if (op == '*')
        *result = x * y;
    else if (op == '/' || op == '%') {
        if (!b || (!u && x == (1UL << 63) && b == -1))
            return 0;
        if (op == '/')
            *result = u ? x / y : (unsigned long)(a / b);
        else
            *result = u ? x % y : (unsigned long)(a % b);
    } else if (op == SHL || op == SHR) {
        if (y >= 64)
            return 0;
        if (op == SHL)
            *result = x << y;
        else
            *result = u ? x >> y : (unsigned long)(a >> y);
    } else if (op == '|')
        *result = x | y;
    else if (op == '&')
        *result = x & y;
    else if (op == '^')
        *result = x ^ y;
    else if (op == EQ)
        *result = x == y;
    else if (op == NE)
        *result = x != y;
    else if (op == '<')
        *result = u ? x < y : a < b;
    else if (op == '>')
        *result = u ? x > y : a > b;
    else if (op == LE)
        *result = u ? x <= y : a <= b;
    else if (op == GE)
        *result = u ? x >= y : a >= b;
    else if (op == CAST || op == MOVE)
        *result = a;
    else
        return 0;
    return 1;
}
// Use the host's IEEE binary32 / binary64 arithmetic only for real
// constant expressions. Keep payloads as bits throughout IronIR.
static double unpack_real(Type *t, long bits) {
    if (t->kind != REAL) {
        if (t->uns)
            return (double)(unsigned long)bits;
        return (double)bits;
    }
    if (t->size == 4) {
        float f;
        memcpy(&f, &bits, 4);
        return f;
    }
    double d;
    memcpy(&d, &bits, 8);
    return d;
}
// After truncation toward zero, test the magnitude against the actual
// destination width. Negative fractions above -1 convert to unsigned zero.
long integer_from_real(Node *x, int negative, unsigned long value) {
    Type *t = x->type;
    unsigned long high = 1UL << (8 * t->size - 1);
    unsigned long limit = t->uns ? high * 2 - 1 : high - 1 + negative;
    if (value > limit || (t->uns && negative && value))
        error(x->at, "integer constant out of range");
    return normalize(t, negative ? 0UL - value : value);
}
static long pack_real(Node *x, double d) {
    Type *t = x->type;
    long bits = 0;
    if (t->kind == REAL) {
        if (t->size == 4) {
            // Preserve signed infinities without converting a finite
            // out-of-range double to float in the host implementation.
            unsigned long raw;
            memcpy(&raw, &d, 8);
            if ((raw & 0x7fffffffffffffffUL) == 0x7ff0000000000000UL)
                return 0x7f800000UL | ((raw >> 63) << 31);
            if (d > 3.4028234663852886e38 || d < -3.4028234663852886e38)
                error(x->at, "float out of range");
            float f = (float)d;
            memcpy(&bits, &f, 4);
        } else
            memcpy(&bits, &d, 8);
        return bits;
    }
    if (t->boolean)
        return d != 0.0;
    if (t->kind != INT)
        error(x->at, "invalid conversion of floating constant");
    // Never use an out-of-range host cast, even for NaNs or infinities.
    if (!(d > -0x1p64 && d < 0x1p64))
        error(x->at, "integer constant out of range");
    return integer_from_real(x, d < 0, (unsigned long)(d < 0 ? -d : d));
}
static long real_op(Node *x, long a, long b) {
    double l = unpack_real(x->a->type, a);
    if (x->op == CAST)
        return pack_real(x, l);
    if (x->op == FNEG)
        return pack_real(x, -l);
    if (!x->b)
        error(x->at, "expected constant expression");
    double r = unpack_real(x->b->type, b);
    if (x->op == EQ)
        return l == r;
    if (x->op == NE)
        return l != r;
    if (x->op == LE)
        return l <= r;
    if (x->op == GE)
        return l >= r;
    if (x->op == '<')
        return l < r;
    if (x->op == '>')
        return l > r;
    if (x->op == '+')
        return pack_real(x, l + r);
    if (x->op == '-')
        return pack_real(x, l - r);
    if (x->op == '*')
        return pack_real(x, l * r);
    if (x->op == '/' && r != 0.0)
        return pack_real(x, l / r);
    error(x->at, "invalid floating constant expression");
    return 0;
}
// Complex arithmetic is expanded once for both constant evaluation and IronIR.
// Leaves are already evaluated scalar components. No side effects are duplicated.
static Node *scalar(Token *at, int op, Type *t, Node *a, Node *b) {
    Node *n = alloc(sizeof(Node));
    n->op = op;
    n->at = at;
    n->type = t;
    n->a = a;
    n->b = b;
    return n;
}
static Node *converted(Token *at, Type *t, Node *v) {
    if (!v)
        return scalar(at, NUM, t, NULL, NULL);
    return t == v->type ? v : scalar(at, CAST, t, v, NULL);
}
Parts components(Token *at, int op, Type *to, Parts x, Parts y) {
    Type *t = to->is_complex ? to->base : to;
    Node *a = x.re, *b = x.im, *c = y.re, *d = y.im;
    Parts z = {0};
    if (op == PAIR) {
        z.re = a;
        z.im = c;
    } else if (op == REAL_PART || op == IMAG_PART) {
        z.re = op == REAL_PART ? a : b;
    } else if (op == CAST && to->boolean) {
        z.re = scalar(at, '|', to, converted(at, to, a), converted(at, to, b));
    } else if (op == CAST) {
        z.re = converted(at, t, a);
        if (to->is_complex)
            z.im = converted(at, t, b);
    } else if (op == EQ || op == NE) {
        Node *re = scalar(at, op, tint, a, c);
        Node *im = scalar(at, op, tint, converted(at, a->type, b), converted(at, c->type, d));
        z.re = scalar(at, op == EQ ? '&' : '|', tint, re, im);
    } else if (op == FNEG || op == CONJUGATE) {
        z.re = op == FNEG ? scalar(at, FNEG, t, a, NULL) : a;
        z.im = scalar(at, FNEG, t, b, NULL);
    } else if (op == '+' || op == '-') {
        z.re = scalar(at, op, t, a, c);
        z.im = !d ? b : b ? scalar(at, op, t, b, d) : op == '+' ? d : scalar(at, FNEG, t, d, NULL);
    } else if (op == '*' && (!b || !d)) {
        z.re = scalar(at, '*', t, a, c);
        z.im = scalar(at, '*', t, b ? b : a, d ? d : c);
    } else if (op == '/' && !d) {
        z.re = scalar(at, '/', t, a, c);
        z.im = scalar(at, '/', t, b, c);
    } else if (op == '*' || op == '/') {
        // x87's exponent range holds every finite product of two binary64
        // components. Widen before squaring to avoid spurious zeros/infinities.
        Type *w = op == '/' ? twide : t;
        a = converted(at, w, a);
        b = converted(at, w, b);
        c = converted(at, w, c);
        d = converted(at, w, d);
        // There is no wider format for long double. Normalize the largest
        // denominator component to about one, using a representable power
        // of two. Applying the same factor to both operands cancels it out.
        if (op == '/' && extended(t)) {
            Node *scale = scalar(at, DIV_SCALE, w, c, d);
            a = scalar(at, '*', w, a, scale);
            b = scalar(at, '*', w, b, scale);
            c = scalar(at, '*', w, c, scale);
            d = scalar(at, '*', w, d, scale);
        }
        Node *ac = scalar(at, '*', w, a, c), *bd = scalar(at, '*', w, b, d);
        Node *bc = scalar(at, '*', w, b, c), *ad = scalar(at, '*', w, a, d);
        if (op == '*') {
            z.re = scalar(at, '-', t, ac, bd);
            z.im = scalar(at, '+', t, ad, bc);
        } else {
            Node *den = scalar(at, '+', w, scalar(at, '*', w, c, c), scalar(at, '*', w, d, d));
            z.re = converted(at, t, scalar(at, '/', w, scalar(at, '+', w, ac, bd), den));
            z.im = converted(at, t, scalar(at, '/', w, scalar(at, '-', w, bc, ad), den));
        }
    } else
        error(at, "unsupported complex expression");
    return z;
}
static Node *fold_part(Node *v) {
    if (!v || v->op == NUM)
        return v;
    Node *n = scalar(v->at, NUM, v->type, NULL, NULL);
    // Collapse each component before its parent reuses it. Otherwise a
    // chain of complex products could evaluate the same subtree exponentially.
    if (extended(v->type)) {
        char bytes[16];
        store_extended(v, bytes);
        memcpy(&n->val, bytes, 8);
        memcpy(&n->exponent, bytes + 8, 2);
        int negative = n->exponent & 0x8000;
        n->exponent &= 0x7fff;
        return negative ? scalar(v->at, FNEG, v->type, n, NULL) : n;
    }
    n->val = constant_expr(v);
    return n;
}
static Parts constant_parts(Node *x) {
    Parts a = {0}, b = {0};
    if (x->op == COND)
        return constant_parts(constant_truth(x->a) ? x->b : x->c);
    if (!x->a || (x->op != CAST && x->op != PAIR && x->op != CONJUGATE && x->op != FNEG &&
                  x->op != REAL_PART && x->op != IMAG_PART && x->op != EQ && x->op != NE &&
                  x->op != '+' && x->op != '-' && x->op != '*' && x->op != '/'))
        error(x->at, "expected complex constant expression");
    if (x->a->type->is_complex)
        a = constant_parts(x->a);
    else
        a.re = fold_part(x->a);
    if (x->b) {
        if (x->b->type->is_complex)
            b = constant_parts(x->b);
        else
            b.re = fold_part(x->b);
    }
    Parts z = components(x->at, x->op, x->type, a, b);
    z.re = fold_part(z.re);
    z.im = fold_part(z.im);
    return z;
}
Node *constant_real_part(Node *x) {
    return constant_parts(x).re;
}
void store_complex(Node *x, char *p) {
    Parts z = constant_parts(x);
    int size = x->type->base->size;
    if (extended(x->type->base)) {
        store_extended(z.re, p);
        store_extended(z.im, p + size);
        return;
    }
    memcpy(p, &z.re->val, size);
    memcpy(p + size, &z.im->val, size);
}
// Expression folding uses modular bit operations. In a required constant
// expression a signed result must also fit its promoted target type.
// Check the operands before evaluation, including the host's LONG_MIN.
static unsigned long magnitude(long x) {
    return x < 0 ? 0UL - (unsigned long)x : (unsigned long)x;
}
static void check_integer(Node *x, long a, long b) {
    Type *t = x->a->type;
    int bits = t->size * 8, op = x->op;
    if ((op == SHL || op == SHR) && (unsigned long)b >= (unsigned)bits)
        error(x->at, "invalid shift count in constant expression");
    if (t->uns)
        return;
    unsigned long sign = 1UL << (bits - 1);
    long max = (long)(sign - 1), min = -max - 1;
    int overflow = 0;
    if (op == '+')
        overflow = (b > 0 && a > max - b) || (b < 0 && a < min - b);
    else if (op == '-')
        overflow = (b > 0 && a < min + b) || (b < 0 && a > max + b);
    else if (op == '*' && b) {
        unsigned long limit = (a < 0) != (b < 0) ? sign : sign - 1;
        overflow = magnitude(a) > limit / magnitude(b);
    } else if (op == '/' || op == '%')
        overflow = a == min && b == -1;
    else if (op == SHL)
        overflow = a < 0 || (unsigned long)a > ((sign - 1) >> b);
    if (overflow)
        error(x->at, "signed overflow in constant expression");
}
long constant_expr(Node *x) {
    if (extended(x->type) || x->type->is_complex)
        error(x->at, "expected a scalar constant representable in one word");
    if (x->op == NUM)
        return normalize(x->type, x->val);
    if (!x->a)
        error(x->at, "constant expression required");
    if (x->op == COND)
        return constant_expr(constant_truth(x->a) ? x->b : x->c);
    if (x->op == LAND)
        return constant_truth(x->a) && constant_truth(x->b);
    if (x->op == LOR)
        return constant_truth(x->a) || constant_truth(x->b);
    if (x->a->type->is_complex || (x->b && x->b->type->is_complex))
        return constant_real_part(x)->val;
    if (extended(x->a->type))
        return extended_operand(x);
    long a = constant_expr(x->a);
    long b = x->b ? constant_expr(x->b) : 0, r = 0;
    if (x->a->type->kind == REAL || x->type->kind == REAL)
        return real_op(x, a, b);
    if (x->b && x->a->type->kind == INT)
        check_integer(x, a, b);
    if (!evaluate(x->op, x->a->type, a, b, &r))
        error(x->at, "invalid constant expression");
    return normalize(x->type, r);
}
