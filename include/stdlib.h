#ifndef _IRON_STDLIB
#define _IRON_STDLIB
#include <stddef.h>
void exit(int);
void abort(void);
void *calloc(size_t, size_t);
void *malloc(size_t);
void *realloc(void *, size_t);
void free(void *);
int atexit(void (*fn)(void));
char *realpath(const char *, char *);
int mkstemp(char *);
long strtol(const char *, char **, int);
unsigned long strtoul(const char *, char **, int);
double strtod(const char *, char **);
int atoi(const char *);
#define RAND_MAX 2147483647
int rand(void);
void srand(unsigned int);
char *getenv(const char *);
#endif
char *mkdtemp(char *);
