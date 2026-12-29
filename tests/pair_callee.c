#include "pair.h"
Shared global_pair;
Pair replace(Shared *p, Pair value) {
    return atomic_exchange_explicit(p, value, memory_order_seq_cst);
}
int attempt(Shared *p, Pair *expected, Pair desired) {
    return atomic_compare_exchange_strong(p, expected, desired);
}
Pair read_pair(Shared *p) {
    return atomic_load(p);
}
