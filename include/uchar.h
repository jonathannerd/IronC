#ifndef _IRON_UCHAR
#define _IRON_UCHAR
#if __STDC_VERSION__ < 201112L
#error uchar.h requires C11 or later
#endif
#include <stddef.h>
typedef unsigned short char16_t;
typedef unsigned int char32_t;
#include <iron_mbstate.h>
size_t mbrtoc16(char16_t *, const char *, size_t, mbstate_t *);
size_t mbrtoc32(char32_t *, const char *, size_t, mbstate_t *);
size_t c16rtomb(char *, char16_t, mbstate_t *);
size_t c32rtomb(char *, char32_t, mbstate_t *);
#endif
