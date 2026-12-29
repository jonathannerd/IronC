#include "iron.h"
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
static long pack_real(Node *x, double d) {
    Type *t = x->type;
    long bits = 0;
    if (t->kind == REAL) {
        if (t->size == 4) {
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
    if (t->uns) {
        if (!(d > -1.0 && d < 18446744073709551616.0))
            error(x->at, "unsigned constant out of range");
        return normalize(t, (unsigned long)d);
    }
    if (!(d >= -9223372036854775808.0 && d < 9223372036854775808.0))
        error(x->at, "integer constant out of range");
    return normalize(t, (long)d);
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
long constant_expr(Node *x) {
    if (extended(x->type))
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
    if (extended(x->a->type))
        return extended_operand(x);
    long a = constant_expr(x->a);
    long b = x->b ? constant_expr(x->b) : 0, r = 0;
    if (x->a->type->kind == REAL || x->type->kind == REAL)
        return real_op(x, a, b);
    if (!evaluate(x->op, x->a->type, a, b, &r))
        error(x->at, "invalid constant expression");
    return normalize(x->type, r);
}
