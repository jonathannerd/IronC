int fork(void);
int execvp(const char *, char **);
_Noreturn void _exit(int);
int close(int);
int unlink(const char *);
int rmdir(const char *);
#include <sys/types.h>
ssize_t write(int, const void *, size_t);
ssize_t read(int, void *, size_t);
off_t lseek(int, off_t, int);
int isatty(int);
