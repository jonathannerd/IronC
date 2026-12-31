#ifndef _IRON_STDATOMIC
#define _IRON_STDATOMIC
#if __STDC_VERSION__ < 201112L
#error stdatomic.h requires C11 or later
#endif
#include <stdint.h>
#include <stddef.h>

typedef _Atomic _Bool atomic_bool;
typedef _Atomic char atomic_char;
typedef _Atomic signed char atomic_schar;
typedef _Atomic unsigned char atomic_uchar;
typedef _Atomic short atomic_short;
typedef _Atomic unsigned short atomic_ushort;
typedef _Atomic int atomic_int;
typedef _Atomic unsigned atomic_uint;
typedef _Atomic long atomic_long;
typedef _Atomic unsigned long atomic_ulong;
typedef _Atomic long long atomic_llong;
typedef _Atomic unsigned long long atomic_ullong;
typedef _Atomic intptr_t atomic_intptr_t;
typedef _Atomic uintptr_t atomic_uintptr_t;
typedef _Atomic size_t atomic_size_t;
typedef _Atomic ptrdiff_t atomic_ptrdiff_t;
typedef _Atomic intmax_t atomic_intmax_t;
typedef _Atomic uintmax_t atomic_uintmax_t;
typedef _Atomic uint_least8_t atomic_uint_least8_t;
typedef _Atomic int_least8_t atomic_int_least8_t;
typedef _Atomic uint_least16_t atomic_uint_least16_t;
typedef _Atomic int_least16_t atomic_int_least16_t;
typedef _Atomic uint_least32_t atomic_uint_least32_t;
typedef _Atomic int_least32_t atomic_int_least32_t;
typedef _Atomic uint_least64_t atomic_uint_least64_t;
typedef _Atomic int_least64_t atomic_int_least64_t;
typedef _Atomic uint_fast8_t atomic_uint_fast8_t;
typedef _Atomic int_fast8_t atomic_int_fast8_t;
typedef _Atomic uint_fast16_t atomic_uint_fast16_t;
typedef _Atomic int_fast16_t atomic_int_fast16_t;
typedef _Atomic uint_fast32_t atomic_uint_fast32_t;
typedef _Atomic int_fast32_t atomic_int_fast32_t;
typedef _Atomic uint_fast64_t atomic_uint_fast64_t;
typedef _Atomic int_fast64_t atomic_int_fast64_t;
typedef atomic_ushort atomic_char16_t;
typedef atomic_uint atomic_char32_t;
typedef atomic_int atomic_wchar_t;
#define ATOMIC_CHAR16_T_LOCK_FREE 2
#define ATOMIC_CHAR32_T_LOCK_FREE 2
#define ATOMIC_WCHAR_T_LOCK_FREE 2
#define ATOMIC_POINTER_LOCK_FREE 2
#define ATOMIC_BOOL_LOCK_FREE 2
#define ATOMIC_CHAR_LOCK_FREE 2
#define ATOMIC_SHORT_LOCK_FREE 2
#define ATOMIC_INT_LOCK_FREE 2
#define ATOMIC_LONG_LOCK_FREE 2
#define ATOMIC_LLONG_LOCK_FREE 2
#define ATOMIC_VAR_INIT(x) (x)
#define atomic_is_lock_free(obj) __iron_lock_free((obj))
#define atomic_init(obj, value) __iron_store((obj), (value))
#define atomic_load(obj) __iron_load((obj))
#define atomic_store(obj, value) __iron_store((obj), (value))
#define atomic_fetch_add(obj, value) __iron_fetch_add((obj), (value))
#define atomic_fetch_sub(obj, value) __iron_fetch_sub((obj), (value))
#define atomic_fetch_and(obj, value) __iron_fetch_and((obj), (value))
#define atomic_fetch_or(obj, value) __iron_fetch_or((obj), (value))
#define atomic_fetch_xor(obj, value) __iron_fetch_xor((obj), (value))
#define atomic_exchange(obj, value) __iron_exchange((obj), (value))
#define atomic_compare_exchange_strong(obj, exp, value)                                            \
    __iron_compare_exchange((obj), (exp), (value))
#define atomic_compare_exchange_weak(obj, exp, value)                                              \
    atomic_compare_exchange_strong(obj, exp, value)

typedef enum {
    memory_order_relaxed,
    memory_order_consume,
    memory_order_acquire,
    memory_order_release,
    memory_order_acq_rel,
    memory_order_seq_cst
} memory_order;
// All valid requests currently receive sequentially consistent operations.
// Evaluate order arguments once, even when supplied as runtime expressions.
#define __IRON_ORDER(order) ((void)(memory_order)(order))
#define atomic_load_explicit(obj, order) (__IRON_ORDER(order), atomic_load(obj))
#define atomic_store_explicit(obj, v, order) (__IRON_ORDER(order), atomic_store(obj, v))
#define atomic_exchange_explicit(obj, v, order) (__IRON_ORDER(order), atomic_exchange(obj, v))
#define atomic_fetch_add_explicit(obj, v, order) (__IRON_ORDER(order), atomic_fetch_add(obj, v))
#define atomic_fetch_sub_explicit(obj, v, order) (__IRON_ORDER(order), atomic_fetch_sub(obj, v))
#define atomic_fetch_and_explicit(obj, v, order) (__IRON_ORDER(order), atomic_fetch_and(obj, v))
#define atomic_fetch_or_explicit(obj, v, order) (__IRON_ORDER(order), atomic_fetch_or(obj, v))
#define atomic_fetch_xor_explicit(obj, v, order) (__IRON_ORDER(order), atomic_fetch_xor(obj, v))
#define atomic_compare_exchange_strong_explicit(obj, exp, v, yes, no)                              \
    (__IRON_ORDER(yes), __IRON_ORDER(no), atomic_compare_exchange_strong(obj, exp, v))
#define atomic_compare_exchange_weak_explicit(obj, exp, v, yes, no)                                \
    atomic_compare_exchange_strong_explicit(obj, exp, v, yes, no)
#define atomic_thread_fence(order) __iron_fence(order)
#define atomic_signal_fence(order) __iron_fence(order)
#define kill_dependency(y) (y)

typedef struct {
    atomic_bool value;
} atomic_flag;
#define ATOMIC_FLAG_INIT {0}
#define atomic_flag_test_and_set(obj) atomic_exchange(&(obj)->value, 1)
#define atomic_flag_clear(obj) atomic_store(&(obj)->value, 0)
#define atomic_flag_test_and_set_explicit(obj, order)                                              \
    (__IRON_ORDER(order), atomic_flag_test_and_set(obj))
#define atomic_flag_clear_explicit(obj, order) (__IRON_ORDER(order), atomic_flag_clear(obj))
#endif
