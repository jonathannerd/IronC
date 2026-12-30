#include "abi.h"
void *memcpy(void *, const void *, unsigned long);
int main(void) {
    Mixed p = {2.5, -4};
    Mixed q = adjust(p, 0.5, 12);
    if (q.d != 1.25 || q.i != 8 || p.i != -4)
        return 1;
    Vec v = {1.0f, 2.5f, 3.0};
    Vec r = vector(v, 0.5f);
    if (r.a != 1.5f || r.b != 2.0f || r.c != 6.0)
        return 2;
    Triple t = {10, 20, 30};
    Triple u = big(t, 3);
    if (u.x != 13 || u.y != 17 || u.z != 90 || t.z != 30)
        return 3;
    Two a = {9, 3};
    Two b = reverse(a);
    if (b.a != 3 || b.b != 9)
        return 4;
    if (overflow(1, 2, 3, 4, 5, a, 7) != 68)
        return 5;
    if (sse(1, 2, 3, 4, 5, 6, 7, 8, 9) != 5.0)
        return 6;
    if (sum(9, 1, 1.0, 2, 0.5, 3, 1.0, 4, 0.5, 5, 1.0, 6, 0.5, 7, 1.0, 8, 0.5, 9, 1.0) != 35.0)
        return 7;
    Flags flags = {6, -7, 258, 42};
    Flags flipped = flip(flags);
    if (flipped.a != 7 || flipped.b != -9 || flipped.c != 317 || flipped.d != 42)
        return 8;
    if (records(7, p, q, p, q, p, q, p, 13.5, t) != 68)
        return 9;
    Entry entry = {.lo = 3, .hi = 5, .value = 1.25};
    Entry result = change(entry);
    if (result.lo != 8 || result.hi != 5 || result.value != 6.25)
        return 10;
    int data[2][3] = {{1, 2, 3}, {4, 5, 6}};
    if (grid_sum(2, 3, data) != 48 || data[1][2] != 9)
        return 11;
    if (wide(1, 2, 3, 4, 5, 6, 7, 1.0L + 0x1p-63L, 8, 1.0L) != 20 * 0x1p-63L)
        return 12;
    if (varied(7, 1, 1.5L, 0.5, 2, 2.5L, 0.5, 3, 3.5L, 0.5, 4, 4.5L, 0.5, 5, 5.5L, 0.5, 6, 6.5L,
               0.5, 7, 7.5L, 0.5) != 157.5L)
        return 13;
    Wrapped w = {1.0L};
    Wrapped w2 = wrap(w);
    if (w2.x - 1.0L != 0x1p-63L || w.x != 1.0L)
        return 14;
    Overlay o = {.x = 10.5L};
    Overlay o2 = overlay(o);
    if (o2.x != -42.0L || o.x != 10.5L)
        return 15;
    PairOverlay pair = {.words = {43, 1}};
    PairOverlay result_pair = pair_overlay(pair);
    if (result_pair.words[0] != 42 || result_pair.words[1] != 1)
        return 16;
    double parts[2] = {3.25, -4.5};
    float small[2] = {1.5f, 2.75f};
    double _Complex z;
    float _Complex sub;
    memcpy(&z, parts, sizeof z);
    memcpy(&sub, small, sizeof sub);
    float _Complex diff = complex_narrow(z, sub);
    memcpy(small, &diff, sizeof diff);
    if (small[0] != 1.75f || small[1] != -7.25f)
        return 17;
    double _Complex answer = complex_sum(4, sub, z, sub, z, sub, z, diff, z);
    memcpy(parts, &answer, sizeof answer);
    if (parts[0] != 19.25 || parts[1] != -17)
        return 18;
    long double wide_parts[2] = {1 + 0x1p-63L, -3.75L};
    long double _Complex first;
    memcpy(&first, wide_parts, sizeof first);
    long double _Complex wide_result = complex_wide(first, 2, first, (long double _Complex)z);
    memcpy(wide_parts, &wide_result, sizeof wide_result);
    if (wide_parts[0] != 3.25L || wide_parts[1] != -4.5L)
        return 19;
    WideComplex wrap_z = {first};
    WideComplex neg = wrapped_complex(wrap_z);
    if (neg.z != -first)
        return 20;
    wide_result = complex_wide(first, 0);
    memcpy(wide_parts, &wide_result, sizeof wide_result);
    if (wide_parts[0] - 1 != 0x1p-63L || wide_parts[1] != -3.75L)
        return 21;
    int (*fonction)(int) = \u03c0;
    if (变量 != 37 || fonction(5) != 42)
        return 22;
    if (get_increment() != shared_increment || shared_increment(41) != 42)
        return 23;
    AtomPair init = {17, 42}, next_pair = {-11, 73};
    _Atomic(AtomPair) shared = init;
    AtomPair previous = change_pair(&shared, next_pair);
    AtomPair updated = shared;
    if (previous.a != 17 || previous.b != 42 || updated.a != -11 || updated.b != 73)
        return 24;
    BitPair bp = {5, -201, 0x3000000000fULL, 999, 3.125};
    BitPair br = alter_bits(bp);
    if (br.a != 2 || br.b != -212 || br.c != 0x30000000073ULL || br.d != 1000 || br.z != 6.25 ||
        bp.b != -201 || bp.d != 999)
        return 25;
    BitStack bs = {-9000000000000000000LL, 0xffffffffffffffffULL, 65535};
    BitStack changed = alter_stack(bs);
    if (changed.a != -8999999999999999958LL || changed.b != 0x00ff00ff00ff00ffULL ||
        changed.c != 65534 || bs.c != 65535)
        return 26;
    return 0;
}
