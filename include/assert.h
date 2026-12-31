#if __STDC_VERSION__ >= 201112L
#undef static_assert
#define static_assert _Static_assert
#endif
#undef assert
#ifdef NDEBUG
#define assert(e) ((void)0)
#else
#include <stdlib.h>
#define assert(e) ((e) ? (void)0 : abort())
#endif
