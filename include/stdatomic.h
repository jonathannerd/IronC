#ifndef _IRON_STDATOMIC
#define _IRON_STDATOMIC
typedef _Atomic int atomic_int;
typedef _Atomic unsigned atomic_uint;
typedef _Atomic long atomic_long;
typedef _Atomic unsigned long atomic_ulong;
typedef _Atomic long long atomic_llong;
typedef _Atomic unsigned long long atomic_ullong;
#define ATOMIC_INT_LOCK_FREE 2
#define ATOMIC_LONG_LOCK_FREE 2
#define ATOMIC_VAR_INIT(x) (x)
#define atomic_init(obj, value) ((void)(*(obj) = (value)))
#define atomic_load(obj) (*(obj))
#define atomic_store(obj, value) ((void)(*(obj) = (value)))
#define atomic_fetch_add(obj, value) __iron_fetch_add((obj), (value))
#define atomic_fetch_sub(obj, value) __iron_fetch_sub((obj), (value))
#define atomic_exchange(obj, value) __iron_exchange((obj), (value))
#define atomic_compare_exchange_strong(obj, exp, value)                                            \
    __iron_compare_exchange((obj), (exp), (value))
#define atomic_compare_exchange_weak(obj, exp, value)                                              \
    atomic_compare_exchange_strong(obj, exp, value)
#endif
