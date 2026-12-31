#ifndef _IRON_STDNORETURN
#define _IRON_STDNORETURN
#if __STDC_VERSION__ < 201112L
#error stdnoreturn.h requires C11 or later
#endif
#define noreturn _Noreturn
#endif
