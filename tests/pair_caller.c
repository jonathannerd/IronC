#include "pair.h"
static int same(Pair a, Pair b) {
    return a.low == b.low && a.high == b.high;
}
int main(void) {
    Pair a = {0x1234567887654321UL, 0xfedcba9876543210UL};
    Pair b = {0, ~0UL};
    Pair c = {0xffff1111eeee2222UL, 0x789abcde4321fedcUL};
    Pair zero = {0, 0};
    Shared local;
    if ((unsigned long)&global_pair % 16 || (unsigned long)&local % 16)
        return 1;
    if (!same(read_pair(&global_pair), zero))
        return 2;
    atomic_init(&local, a);
    if (!same(replace(&local, b), a) || !same(atomic_load(&local), b))
        return 3;
    atomic_store(&global_pair, c);
    Pair expected = {c.low, 0};
    if (attempt(&global_pair, &expected, a) || !same(expected, c) ||
        !same(atomic_load(&global_pair), c))
        return 4;
    if (!attempt(&global_pair, &expected, a) || !same(expected, c) ||
        !same(read_pair(&global_pair), a))
        return 5;
    if (!same(atomic_exchange(&global_pair, b), a))
        return 6;
    expected = a;
    if (atomic_compare_exchange_strong(&global_pair, &expected, c) || !same(expected, b))
        return 7;
    if (!atomic_compare_exchange_strong(&global_pair, &expected, zero) ||
        !same(read_pair(&global_pair), zero))
        return 8;
    return 0;
}
