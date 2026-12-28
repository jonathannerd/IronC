#ifndef _IRON_FCNTL
#define _IRON_FCNTL
#include <sys/types.h>
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#ifdef __APPLE__
#define O_APPEND 8
#define O_CREAT 512
#define O_TRUNC 1024
#define O_EXCL 2048
#define O_CLOEXEC 16777216
#else
#define O_APPEND 1024
#define O_CREAT 64
#define O_TRUNC 512
#define O_EXCL 128
#define O_CLOEXEC 524288
#endif
int open(const char *, int, ...);
#endif
