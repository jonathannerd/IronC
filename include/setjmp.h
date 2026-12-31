#ifndef _IRON_SETJMP
#define _IRON_SETJMP
#ifdef __APPLE__
typedef int jmp_buf[37];
#else
typedef long jmp_buf[25];
#endif
int setjmp(jmp_buf);
#if __STDC_VERSION__ >= 201112L
_Noreturn
#endif
void longjmp(jmp_buf, int);
#endif
