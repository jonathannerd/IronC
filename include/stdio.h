#ifndef _IRON_STDIO
#define _IRON_STDIO
#include <stddef.h>
#include <stdarg.h>
#ifndef _IRON_FILE_TYPE
#define _IRON_FILE_TYPE
typedef struct _FILE FILE;
#endif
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
#ifdef __APPLE__
typedef long fpos_t;
#else
typedef struct {
    long offset;
    unsigned long state;
} fpos_t;
#endif
int fgetpos(FILE *, fpos_t *);
int fsetpos(FILE *, const fpos_t *);
size_t fread(void *, size_t, size_t, FILE *);
size_t fwrite(const void *, size_t, size_t, FILE *);
int fprintf(FILE *, const char *, ...);
int printf(const char *, ...);
int snprintf(char *, size_t, const char *, ...);
int vfprintf(FILE *, const char *, va_list);
int vsnprintf(char *, size_t, const char *, va_list);
int putchar(int);
int fputc(int, FILE *);
int putc(int, FILE *);
int fputs(const char *, FILE *);
int puts(const char *);
int scanf(const char *, ...);
int vscanf(const char *, va_list);
int vsscanf(const char *, const char *, va_list);
int vfscanf(FILE *, const char *, va_list);
void perror(const char *);
int rename(const char *, const char *);
int remove(const char *);
#ifdef __APPLE__
#define L_tmpnam 1024
#define BUFSIZ 1024
#else
#define L_tmpnam 20
#define BUFSIZ 8192
#endif
#define SEEK_CUR 1
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
void setbuf(FILE *, char *);
int setvbuf(FILE *, char *, int, size_t);
int fileno(FILE *);
int getc(FILE *);
int fgetc(FILE *);
int getchar(void);
int ungetc(int, FILE *);
int feof(FILE *);
void clearerr(FILE *);
FILE *freopen(const char *, const char *, FILE *);
FILE *tmpfile(void);
char *tmpnam(char *);
int sprintf(char *, const char *, ...);
int vsprintf(char *, const char *, va_list);
int vprintf(const char *, va_list);
int sscanf(const char *, const char *, ...);
int fscanf(FILE *, const char *, ...);
#endif
