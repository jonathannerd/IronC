#include <errno.h>
#include <limits.h>
#include <time.h>

// Proleptic Gregorian calendar in UTC. Year 1 starts 719162 days before
// the Unix epoch. Division must round down for dates before the epoch.
static long floor_div(long x, long d) {
    return x / d - (x % d < 0);
}
static int leap(long year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}
static int month_days(long year, int month) {
    static const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return lengths[month] + (month == 1 && leap(year));
}
static long jan1(long year) {
    long y = year - 1;
    return 365 * y + floor_div(y, 4) - floor_div(y, 100) + floor_div(y, 400) - 719162;
}
struct tm *gmtime_r(const time_t *clock, struct tm *t) {
    long days = floor_div(*clock, 86400);
    long seconds = *clock % 86400;
    if (seconds < 0)
        seconds += 86400;
    long era = floor_div(days + 719162, 146097);
    int day = days + 719162 - era * 146097;
    // The last day of a full cycle belongs to its fourth century, and
    // the last leap day of a four-year block belongs to its fourth year.
    int century = day / 36524;
    if (century == 4)
        century = 3;
    day -= century * 36524;
    int blocks = day / 1461;
    day %= 1461;
    int years = day / 365;
    if (years == 4)
        years = 3;
    day -= years * 365;
    long year = 400 * era + 100 * century + 4 * blocks + years + 1;
    if (year - 1900 < INT_MIN || year - 1900 > INT_MAX) {
        errno = EOVERFLOW;
        return NULL;
    }
    t->tm_year = year - 1900;
    t->tm_yday = day;
    int month = 0;
    while (day >= month_days(year, month)) {
        day -= month_days(year, month);
        ++month;
    }
    t->tm_mon = month;
    t->tm_mday = day + 1;
    t->tm_wday = ((days + 4) % 7 + 7) % 7;
    t->tm_hour = seconds / 3600;
    t->tm_min = seconds / 60 % 60;
    t->tm_sec = seconds % 60;
    t->tm_isdst = 0;
    t->tm_gmtoff = 0;
    t->tm_zone = "UTC";
    return t;
}
struct tm *localtime_r(const time_t *clock, struct tm *t) {
    return gmtime_r(clock, t);
}
static struct tm broken;
struct tm *gmtime(const time_t *clock) {
    return gmtime_r(clock, &broken);
}
struct tm *localtime(const time_t *clock) {
    return localtime_r(clock, &broken);
}
time_t mktime(struct tm *t) {
    long carry = floor_div(t->tm_mon, 12);
    long year = (long)t->tm_year + 1900 + carry;
    int month = t->tm_mon - carry * 12;
    long days = jan1(year) + t->tm_mday - 1;
    for (int j = 0; j < month; ++j)
        days += month_days(year, j);
    // All fields are ints. Even their most extreme combinations fit in
    // signed 64-bit seconds, though the normalized year may not fit an int.
    time_t seconds = days * 86400 + 3600L * t->tm_hour + 60L * t->tm_min + t->tm_sec;
    return gmtime_r(&seconds, t) ? seconds : -1;
}
