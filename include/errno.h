#define EINTR 4
#ifdef __APPLE__
int *__error(void);
#define errno (*__error())
#else
int *__errno_location(void);
#define errno (*__errno_location())
#endif
#define ENOENT 2
#define EINVAL 22
#define ENOMEM 12
#define EDOM 33
#define ERANGE 34
#ifdef __APPLE__
#define EILSEQ 92
#define ENOSYS 78
#define EAGAIN 35
#define EOVERFLOW 84
#else
#define EILSEQ 84
#define ENOSYS 38
#define EAGAIN 11
#define EOVERFLOW 75
#endif
#define EWOULDBLOCK EAGAIN
