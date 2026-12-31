#include <stdatomic.h>

#ifdef WIDE
typedef double _Complex Number;
typedef double Part;
#else
typedef float _Complex Number;
typedef float Part;
#endif
typedef _Atomic(Number) Shared;
_Static_assert(sizeof(Shared) == 2 * sizeof(Part), "two components");
_Static_assert(_Alignof(Shared) == sizeof(Shared), "atomic alignment");

void *memcpy(void *, const void *, unsigned long);
static Number make(Part re, Part im) {
    Part parts[2] = {re, im};
    Number result;
    memcpy(&result, parts, sizeof result);
    return result;
}

#ifdef THREADED
static Shared sum;
static atomic_int invalid, calls;
static Number step(void) {
    calls++;
    return make(1, -1);
}
void *increment(void *unused) {
    (void)unused;
    for (int i = 0; i < 6000; i++) {
        Number snapshot = (sum += step());
        Part parts[2];
        memcpy(parts, &snapshot, sizeof parts);
        if (parts[0] != -parts[1])
            invalid = 1;
        snapshot = atomic_load(&sum);
        memcpy(parts, &snapshot, sizeof parts);
        if (parts[0] != -parts[1])
            invalid = 1;
    }
    return 0;
}
int check_results(void) {
    return invalid || calls != 24000 || sum != make(24000, -24000);
}
#else
extern Shared shared;
Number replace(Shared *, Number);
Number accumulate(Shared *, Number);
int change(Shared *, Number *, Number);
#ifndef CALLER_ONLY
Shared shared;
Number replace(Shared *p, Number v) {
    return atomic_exchange(p, v);
}
Number accumulate(Shared *p, Number v) {
    return *p += v;
}
int change(Shared *p, Number *expected, Number desired) {
    return atomic_compare_exchange_strong(p, expected, desired);
}
#endif
#ifndef CALLEE_ONLY
int main(void) {
    Shared local;
    atomic_init(&local, make(2, 3));
    if ((unsigned long)&local % sizeof local || (unsigned long)&shared % sizeof shared)
        return 1;
    if (replace(&local, make(4, 2)) != make(2, 3) || atomic_load(&local) != make(4, 2))
        return 2;
    Number expected = make(4, 3);
    if (change(&local, &expected, make(1, 2)) || expected != make(4, 2))
        return 3;
    if (!change(&local, &expected, make(21, 1)) || (local *= 2) != make(42, 2))
        return 4;
    if ((local -= make(0, 2)) != 42 || local != 42)
        return 5;
    atomic_store(&shared, make(20, -2));
    if (accumulate(&shared, make(22, 2)) != 42 || shared != 42)
        return 6;
    // The imaginary components compare numerically equal. Their sign
    // bits differ and compare-exchange must report a failed observation.
    expected = make(42, -0.0);
    if (change(&shared, &expected, 0) || expected != make(42, 0))
        return 7;
    if (!change(&shared, &expected, make(7, -1)) || shared != make(7, -1))
        return 8;
    return 0;
}
#endif
#endif
