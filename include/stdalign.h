#ifndef _IRON_STDALIGN
#define _IRON_STDALIGN
#if __STDC_VERSION__ < 201112L
#error stdalign.h requires C11 or later
#endif
#define alignas _Alignas
#define alignof _Alignof
#define __alignas_is_defined 1
#define __alignof_is_defined 1
#endif
