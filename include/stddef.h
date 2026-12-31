#ifndef _IRON_STDDEF
#define _IRON_STDDEF
typedef unsigned long size_t;
typedef long ptrdiff_t;
typedef int wchar_t;
#if __STDC_VERSION__ >= 201112L
#ifdef __APPLE__
typedef long double max_align_t;
#else
typedef struct {
    long long __integer;
    _Alignas(16) long double __floating;
} max_align_t;
#endif
#endif
#define NULL ((void *)0)
#define offsetof(T, m) __builtin_offsetof(T, m)
#endif
