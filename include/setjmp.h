#ifndef _IRON_SETJMP
#define _IRON_SETJMP
#ifdef __APPLE__
typedef int jmp_buf[37];
#else
typedef long jmp_buf[25];
#endif
int setjmp(jmp_buf);
_Noreturn void longjmp(jmp_buf, int);
#endif
