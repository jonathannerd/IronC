#undef assert
#ifdef NDEBUG
#define assert(e) ((void)0)
#else
#include <stdlib.h>
#define assert(e) ((e) ? (void)0 : abort())
#endif
