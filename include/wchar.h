#ifndef _IRON_WCHAR
#define _IRON_WCHAR
#include <stddef.h>
#ifdef __APPLE__
typedef int wint_t;
#else
typedef unsigned int wint_t;
#endif
#define WEOF ((wint_t)-1)
#define WCHAR_MIN (-2147483647 - 1)
#define WCHAR_MAX 2147483647
size_t wcslen(const wchar_t *);
int wcscmp(const wchar_t *, const wchar_t *);
#endif
