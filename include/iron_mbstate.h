#ifndef _IRON_MBSTATE
#define _IRON_MBSTATE
// Opaque state with the target library's size and alignment.
typedef struct {
#ifdef __APPLE__
    unsigned long storage[16];
#else
    unsigned int storage[2];
#endif
} mbstate_t;
#endif
