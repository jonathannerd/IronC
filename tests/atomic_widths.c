#include <stdatomic.h>
#include <limits.h>
#include <stdint.h>
_Static_assert(sizeof(atomic_int_fast16_t) == sizeof(int_fast16_t), "fast16");
_Static_assert(sizeof(atomic_uint_fast32_t) == sizeof(uint_fast32_t), "fast32");

static int orders;
static memory_order order(void) {
    orders++;
    return memory_order_acquire;
}
static atomic_flag busy = ATOMIC_FLAG_INIT;
static struct {
    unsigned char before;
    atomic_uchar byte;
    atomic_short word;
    unsigned char after;
} data = {0x5a, ATOMIC_VAR_INIT(254), ATOMIC_VAR_INIT(-10), 0xa5};
int main(void) {
    atomic_bool flag;
    atomic_init(&flag, 0);
    if (atomic_exchange(&flag, 7) || !atomic_load(&flag))
        return 1;
    if (atomic_flag_test_and_set_explicit(&busy, order()) || !atomic_flag_test_and_set(&busy))
        return 2;
    atomic_flag_clear_explicit(&busy, memory_order_release);
    if (atomic_flag_test_and_set(&busy) || orders != 1)
        return 3;
    if (!atomic_is_lock_free(&data.byte) || !atomic_is_lock_free(&data.word))
        return 4;
    if (atomic_fetch_add_explicit(&data.byte, 4, memory_order_relaxed) != 254 || data.byte != 2 ||
        atomic_fetch_sub(&data.byte, 3) != 2 || data.byte != 255)
        return 5;
    if (atomic_exchange(&data.word, SHRT_MAX) != -10 || ++data.word != SHRT_MIN)
        return 6;
    short expected = 0;
    if (atomic_compare_exchange_strong(&data.word, &expected, 31) || expected != SHRT_MIN)
        return 7;
    if (!atomic_compare_exchange_strong_explicit(&data.word, &expected, 31, memory_order_acq_rel,
                                                 memory_order_acquire))
        return 8;
    if (atomic_fetch_and(&data.byte, 0x35) != 255 || atomic_fetch_xor(&data.byte, 0xf0) != 0x35 ||
        atomic_fetch_or(&data.byte, 0x0a) != 0xc5 || data.byte != 0xcf)
        return 9;
    if ((data.word &= 3) != 3 || (data.word |= 16) != 19 || (data.word ^= 2) != 17)
        return 10;
    atomic_store(&data.byte, 0x80);
    unsigned char c = 0;
    if (atomic_compare_exchange_strong(&data.byte, &c, 3) || c != 0x80)
        return 11;
    if (data.before != 0x5a || data.after != 0xa5)
        return 12;
    atomic_ulong u = 0x100000000UL;
    if (atomic_fetch_or_explicit(&u, 1UL, memory_order_relaxed) != 0x100000000UL ||
        atomic_fetch_and_explicit(&u, 1UL, memory_order_acq_rel) != 0x100000001UL)
        return 13;
    atomic_signal_fence(memory_order_acquire);
    atomic_thread_fence(memory_order_seq_cst);
    atomic_int a[2] = {1, 2};
    int i = 0;
    if (atomic_fetch_xor_explicit(&a[i++], 4, order()) != 1 || i != 1 ||
        atomic_load_explicit(&a[0], memory_order_acquire) != 5 || orders != 2)
        return 14;
    int slots[8] = {4, 5, 6, 7, 8, 9, 10, 11};
    int *_Atomic current = slots;
    if (atomic_fetch_add(&current, 3) != slots || *atomic_load(&current) != 7)
        return 15;
    if (atomic_fetch_sub_explicit(&current, 2, memory_order_relaxed) != slots + 3 ||
        current != slots + 1 || *(++current) != 6)
        return 16;
    int *pos = slots;
    if (atomic_compare_exchange_strong(&current, &pos, slots + 7) || pos != slots + 2)
        return 17;
    if (!atomic_compare_exchange_strong(&current, &pos, slots + 7) || *current != 11)
        return 18;
    _Atomic(int *) other;
    atomic_init(&other, slots + 1);
    if (*atomic_exchange(&other, slots + 4) != 5 || *other != 8)
        return 19;
    return 0;
}
