#ifndef _IRON_TIME
#define _IRON_TIME
#include <sys/types.h>
#define CLOCKS_PER_SEC 1000000L
#ifdef __APPLE__
typedef unsigned long clock_t;
#else
typedef long clock_t;
#endif
struct tm {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
    long tm_gmtoff;
    const char *tm_zone;
};
struct timespec {
    time_t tv_sec;
    long tv_nsec;
};
#if __STDC_VERSION__ >= 201112L
#define TIME_UTC 1
int timespec_get(struct timespec *, int);
#endif
struct tm *gmtime_r(const time_t *, struct tm *);
struct tm *localtime_r(const time_t *, struct tm *);
clock_t clock(void);
time_t time(time_t *);
double difftime(time_t, time_t);
struct tm *localtime(const time_t *);
struct tm *gmtime(const time_t *);
time_t mktime(struct tm *);
char *asctime(const struct tm *);
char *ctime(const time_t *);
size_t strftime(char *, size_t, const char *, const struct tm *);
#endif
