#include <stdatomic.h>
typedef struct {
    unsigned n, complement;
} Check;
static _Atomic(Check) progress = {0, ~0U};
static atomic_int torn;
static _Atomic(double) units;
static _Atomic(float) halves;
static atomic_int attempts;
static double quarter(void) {
    attempts++;
    return 0.25;
}
static atomic_int counter;
static atomic_ushort small;
static atomic_uchar bytes;
static atomic_uint toggles;
static atomic_flag busy = ATOMIC_FLAG_INIT;
static int protected_count;
static _Atomic(long) tally;
void *increment(void *unused) {
    (void)unused;
    for (int i = 0; i < 6000; i++) {
        Check before = atomic_load(&progress);
        for (;;) {
            if (before.complement != ~before.n) {
                torn = 1;
                return 0;
            }
            Check after = {before.n + 1, ~(before.n + 1)};
            if (atomic_compare_exchange_weak(&progress, &before, after))
                break;
        }
        units += quarter();
        halves += 0.5f;
        counter++;
        atomic_fetch_add_explicit(&small, 1, memory_order_relaxed);
        atomic_fetch_add(&bytes, 3);
        atomic_fetch_xor(&toggles, 0x12345);
        while (atomic_flag_test_and_set_explicit(&busy, memory_order_acquire)) {
        }
        protected_count++;
        atomic_flag_clear_explicit(&busy, memory_order_release);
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
    if (small != 24000 || bytes != (unsigned char)72000 || toggles || protected_count != 24000)
        return 7;
    if (units != 6000.0 || halves != 12000.0f || attempts != 24000)
        return 9;
    Check finish = progress;
    if (torn || finish.n != 24000 || finish.complement != ~24000U)
        return 8;
    atomic_store(&counter, 0);
    return counter;
}
