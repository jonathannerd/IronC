#ifndef _IRON_STDLIB
#define _IRON_STDLIB
#include <stddef.h>
_Noreturn void exit(int);
_Noreturn void quick_exit(int);
_Noreturn void _Exit(int);
_Noreturn void abort(void);
void *calloc(size_t, size_t);
void *malloc(size_t);
void *aligned_alloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);
int atexit(void (*fn)(void));
int at_quick_exit(void (*fn)(void));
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
#endif
