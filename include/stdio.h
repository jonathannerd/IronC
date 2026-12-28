#ifndef _IRON_STDIO
#define _IRON_STDIO
#include <stddef.h>
#include <stdarg.h>
typedef struct _FILE FILE;
#ifdef __APPLE__
#define stdin __stdinp
#define stdout __stdoutp
#define stderr __stderrp
#endif
extern FILE *stdin, *stdout, *stderr;
#define SEEK_SET 0
#define SEEK_END 2
#define EOF (-1)
FILE *fopen(const char *, const char *);
FILE *fdopen(int, const char *);
int fclose(FILE *);
int fflush(FILE *);
char *fgets(char *, int, FILE *);
int ferror(FILE *);
long ftell(FILE *);
int fseek(FILE *, long, int);
void rewind(FILE *);
size_t fread(void *, size_t, size_t, FILE *);
size_t fwrite(const void *, size_t, size_t, FILE *);
int fprintf(FILE *, const char *, ...);
int printf(const char *, ...);
int snprintf(char *, size_t, const char *, ...);
int vfprintf(FILE *, const char *, va_list);
int vsnprintf(char *, size_t, const char *, va_list);
int putchar(int);
int fputc(int, FILE *);
int fputs(const char *, FILE *);
int puts(const char *);
int scanf(const char *, ...);
void perror(const char *);
int rename(const char *, const char *);
int remove(const char *);
#endif
