#ifndef _IRON_STDDEF
#define _IRON_STDDEF
typedef unsigned long size_t;
typedef long ptrdiff_t;
typedef int wchar_t;
#define NULL ((void *)0)
#define offsetof(T, m) __builtin_offsetof(T, m)
#endif
