#ifndef _IRON_STDLIB
#define _IRON_STDLIB
#include <stddef.h>
#if __STDC_VERSION__ >= 201112L
_Noreturn void exit(int);
_Noreturn void quick_exit(int);
_Noreturn void _Exit(int);
_Noreturn void abort(void);
#else
void exit(int);
void _Exit(int);
void abort(void);
#endif
void *calloc(size_t, size_t);
void *malloc(size_t);
#if __STDC_VERSION__ >= 201112L
void *aligned_alloc(size_t, size_t);
#endif
void *realloc(void *, size_t);
void free(void *);
int atexit(void (*fn)(void));
#if __STDC_VERSION__ >= 201112L
int at_quick_exit(void (*fn)(void));
#endif
char *realpath(const char *, char *);
int mkstemp(char *);
long strtol(const char *, char **, int);
unsigned long strtoul(const char *, char **, int);
long long strtoll(const char *, char **, int);
unsigned long long strtoull(const char *, char **, int);
long atol(const char *);
long long atoll(const char *);
double atof(const char *);
double strtod(const char *, char **);
float strtof(const char *, char **);
long double strtold(const char *, char **);
int atoi(const char *);
#define RAND_MAX 2147483647
int rand(void);
void srand(unsigned int);
char *getenv(const char *);
char *mkdtemp(char *);
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
void *bsearch(const void *, const void *, size_t, size_t, int (*)(const void *, const void *));
int abs(int);
long labs(long);
long long llabs(long long);
typedef struct {
    int quot, rem;
} div_t;
typedef struct {
    long quot, rem;
} ldiv_t;
typedef struct {
    long long quot, rem;
} lldiv_t;
div_t div(int, int);
ldiv_t ldiv(long, long);
lldiv_t lldiv(long long, long long);
int system(const char *);
#ifdef __APPLE__
int ___mb_cur_max(void);
#define MB_CUR_MAX ((size_t)___mb_cur_max())
#else
size_t __ctype_get_mb_cur_max(void);
#define MB_CUR_MAX (__ctype_get_mb_cur_max())
#endif
int mblen(const char *, size_t);
int mbtowc(wchar_t *, const char *, size_t);
int wctomb(char *, wchar_t);
size_t mbstowcs(wchar_t *, const char *, size_t);
size_t wcstombs(char *, const wchar_t *, size_t);
#endif
