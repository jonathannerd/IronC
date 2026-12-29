#include "pair.h"
#if !defined(__IRON_CX16__) || !__IRON_CX16__
#error CX16 feature switch was lost
#endif
static Shared counters = {0, ~0UL};
static atomic_int torn;
void *increment(void *unused) {
    (void)unused;
    for (int i = 0; i < 6000; ++i) {
        Pair before = atomic_load(&counters);
        for (;;) {
            if (before.high != ~before.low) {
                torn = 1;
                return 0;
            }
            Pair after = {before.low + 1, ~(before.low + 1)};
            if (atomic_compare_exchange_weak(&counters, &before, after))
                break;
        }
    }
    return 0;
}
int check_results(void) {
    Pair finish = counters;
    if (torn || finish.low != 24000 || finish.high != ~24000UL)
        return 1;
    return 0;
}
#ifndef THREADED
static int calls;
static Shared *address(void) {
    ++calls;
    return &counters;
}
int main(void) {
    struct Box {
        int tag;
        Shared value[2];
        int end;
    } box;
    box.tag = 3;
    box.end = 5;
    Pair a = {99, 123}, b = {0, ~0UL};
    if (!atomic_is_lock_free(&box.value[0]) || (unsigned long)&box.value[1] % 16)
        return 1;
    if (atomic_load(address()).high != ~0UL || calls != 1)
        return 2;
    if (atomic_exchange(address(), a).low != 0 || calls != 2)
        return 3;
    box.value[0] = counters;
    box.value[1] = b;
    Pair old = atomic_exchange(&box.value[0], b);
    if (old.low != 99 || old.high != 123 || box.tag != 3 || box.end != 5)
        return 4;
    if (atomic_compare_exchange_strong(address(), &b, a) || b.low != 99 || b.high != 123 ||
        calls != 3)
        return 5;
    if (atomic_compare_exchange_strong(&box.value[0], &old, a) || old.low || old.high != ~0UL)
        return 6;
    Pair zero = {0, 0};
    Pair result = (counters = zero);
    if (result.low || result.high || atomic_load(&counters).high)
        return 7;
    return 0;
}
#endif
