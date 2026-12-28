#include "abi.h"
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
    return 0;
}
