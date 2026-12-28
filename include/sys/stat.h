#ifndef _IRON_STAT
#define _IRON_STAT
#ifdef __APPLE__
typedef unsigned short mode_t;
#else
typedef unsigned int mode_t;
#endif
int chmod(const char *, mode_t);
#endif
