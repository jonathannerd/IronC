#include <stdatomic.h>
static atomic_int counter;
static _Atomic(long) tally;
void *increment(void *unused) {
    (void)unused;
    for (int i = 0; i < 6000; i++) {
        counter++;
        atomic_fetch_add(&tally, 3);
    }
    return 0;
}
int check_results(void) {
    if (atomic_load(&counter) != 24000 || atomic_load(&tally) != 72000)
        return 1;
    if (atomic_exchange(&counter, -3) != 24000)
        return 2;
    int expected = 4;
    if (atomic_compare_exchange_strong(&counter, &expected, 5) || expected != -3)
        return 3;
    if (!atomic_compare_exchange_strong(&counter, &expected, 5) || counter != 5)
        return 4;
    if (atomic_fetch_sub(&tally, 10) != 72000)
        return 5;
    if ((tally -= 2) != 71988 || ++counter != 6)
        return 6;
    atomic_store(&counter, 0);
    return counter;
}
