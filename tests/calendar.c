#include <errno.h>
#include <limits.h>
#include <string.h>
#include <time.h>

#if !defined(__DATE__) || !defined(__TIME__) || !defined(__LINE__) || !defined(__FILE__)
#error missing predefined macros
#endif
_Static_assert(sizeof(__DATE__) == 12 && sizeof(__TIME__) == 9, "calendar macro sizes");

int main(void) {
    time_t before = -1;
    struct tm t;
    if (gmtime_r(&before, &t) != &t || t.tm_year != 69 || t.tm_mon != 11 || t.tm_mday != 31 ||
        t.tm_hour != 23 || t.tm_min != 59 || t.tm_sec != 59 || t.tm_wday != 3 || t.tm_yday != 364)
        return 1;
    t.tm_year = 101;
    t.tm_mon = -10;
    t.tm_mday = 1;
    t.tm_hour = 1;
    t.tm_min = -60;
    t.tm_sec = -1;
    if (mktime(&t) != 951868799 || t.tm_year != 100 || t.tm_mon != 1 || t.tm_mday != 29 ||
        t.tm_yday != 59 || t.tm_wday != 2 || t.tm_isdst || t.tm_gmtoff || strcmp(t.tm_zone, "UTC"))
        return 2;
    time_t stamp = 2147483648L;
    struct tm *future = localtime(&stamp);
    if (!future || future->tm_year != 138 || mktime(future) != stamp)
        return 3;
    stamp = LONG_MIN;
    errno = 0;
    if (gmtime(&stamp) || errno != EOVERFLOW)
        return 4;
    stamp = LONG_MAX;
    errno = 0;
    if (localtime_r(&stamp, &t) || errno != EOVERFLOW)
        return 5;
    struct tm edge = {.tm_year = INT_MAX, .tm_mon = 11, .tm_mday = 31};
    stamp = mktime(&edge);
    if (stamp < 0 || edge.tm_year != INT_MAX)
        return 6;
    edge.tm_mday++;
    errno = 0;
    if (mktime(&edge) != -1 || errno != EOVERFLOW)
        return 7;
    struct timespec ts;
    if (timespec_get(&ts, 0) || timespec_get(&ts, TIME_UTC) != TIME_UTC || ts.tv_nsec < 0 ||
        ts.tv_nsec >= 1000000000L)
        return 8;
    return 0;
}
