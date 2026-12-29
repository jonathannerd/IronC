#include <stdatomic.h>
typedef struct {
    unsigned lo, hi;
} Pair;
typedef struct {
    unsigned short x, y;
} Two;
typedef struct {
    unsigned char x, y;
} Bytes;
typedef struct {
    unsigned char x;
} Flag;
typedef union {
    unsigned bits;
    float number;
} Overlay;
static _Atomic(Pair) shared;
static _Atomic(Two) halves;
static _Atomic(Bytes) bytes;
static _Atomic(Flag) flag;
static _Atomic(Overlay) view;
_Static_assert(sizeof(shared) == 8 && _Alignof(_Atomic(Pair)) == 8, "aligned representation");
_Static_assert(_Alignof(_Atomic(Bytes)) == 2 && _Alignof(_Atomic(Two)) == 4, "narrow alignment");
static int count;
static _Atomic(Pair) *where(void) {
    count++;
    return &shared;
}
static Pair make(unsigned x) {
    Pair p = {x, ~x};
    return p;
}
static int check(Pair p, unsigned n) {
    return p.lo == n && p.hi == ~n;
}
int main(void) {
    Pair start = make(11), expected = make(13);
    atomic_init(where(), start);
    if (count != 1 || !atomic_is_lock_free(&shared) || !check(shared, 11))
        return 1;
    Pair old = atomic_exchange_explicit(where(), make(12), memory_order_acq_rel);
    if (count != 2 || !check(old, 11) || !check(atomic_load(&shared), 12))
        return 2;
    if (atomic_compare_exchange_strong(&shared, &expected, make(14)) || !check(expected, 12))
        return 3;
    if (!atomic_compare_exchange_weak(&shared, &expected, make(15)) || !check(expected, 12))
        return 4;
    if (atomic_load(&shared).lo != 15 || !check(atomic_exchange(&shared, start), 15))
        return 5;
    shared = make(42);
    _Atomic(Pair) local = shared;
    if (!check(local, 42) || (shared = start).hi != ~11U)
        return 6;
    Two h = {0x3456, 0xabcd};
    Bytes b = {0x89, 0xef};
    Flag one = {0xff};
    atomic_store(&halves, h);
    atomic_store(&bytes, b);
    atomic_store(&flag, one);
    h.x = 6;
    b.y = 1;
    one.x = 9;
    if (atomic_compare_exchange_strong(&halves, &h, h) || h.x != 0x3456)
        return 7;
    if (atomic_compare_exchange_strong(&bytes, &b, b) || b.y != 0xef)
        return 8;
    if (atomic_compare_exchange_strong(&flag, &one, one) || one.x != 0xff)
        return 9;
    if (atomic_exchange(&bytes, b).x != 0x89 || atomic_load(&flag).x != 255 ||
        atomic_load(&halves).y != 0xabcd)
        return 10;
    Overlay val = {.number = 1.5f};
    view = val;
    if (atomic_load(&view).number != 1.5f)
        return 11;
    return 0;
}
