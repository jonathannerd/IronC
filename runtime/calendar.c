#include <errno.h>
#include <limits.h>
#include <time.h>
#include "format_cursor.h"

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

// C-locale calendar formatting. Reserve the terminator when opening the
// buffer so that neither nested composite formats nor padding can overrun it.
typedef struct {
    char *data;
    wchar_t *wide;
    size_t used, limit;
} DateText;
static int character(DateText *s, int c) {
    if (s->used == s->limit)
        return 0;
    if (s->wide)
        s->wide[s->used++] = c;
    else
        s->data[s->used++] = c;
    return 1;
}
static int text(DateText *s, const char *name, int abbreviated) {
    for (int j = 0; name[j] && (!abbreviated || j < 3); ++j)
        if (!character(s, name[j]))
            return 0;
    return 1;
}
static int digits(DateText *s, long value, int width, int space) {
    unsigned long v = value < 0 ? 0UL - (unsigned long)value : (unsigned long)value;
    char number[24];
    int n = 0;
    do {
        number[n++] = '0' + v % 10;
        v /= 10;
    } while (v);
    if (value < 0 && !character(s, '-'))
        return 0;
    while (n < width)
        number[n++] = space ? ' ' : '0';
    while (n)
        if (!character(s, number[--n]))
            return 0;
    return 1;
}
// The Thursday of an ISO week determines its year. Its zero-based
// day number divided by seven then gives the zero-based week.
static long iso_value(const struct tm *t, int week) {
    long year = (long)t->tm_year + 1900;
    long thursday = (long)t->tm_yday + 3 - ((long)t->tm_wday + 6) % 7;
    if (thursday < 0) {
        --year;
        thursday += 365 + leap(year);
    } else if (thursday >= 365 + leap(year)) {
        thursday -= 365 + leap(year);
        ++year;
    }
    return week ? thursday / 7 + 1 : year;
}
static int format_date(DateText *s, Cursor format, const struct tm *t) {
    static const char *days[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                 "Thursday", "Friday", "Saturday"};
    static const char *months[] = {"January",   "February", "March",    "April",
                                   "May",       "June",     "July",     "August",
                                   "September", "October",  "November", "December"};
    while (fmt_peek(&format)) {
        int c = fmt_take(&format);
        if (c != '%') {
            if (!character(s, c))
                return 0;
            continue;
        }
        c = fmt_take(&format);
        if (c == 'E' || c == 'O')
            c = fmt_take(&format);
        int width = 2;
        long value = 0;
        const char *part = NULL;
        switch (c) {
        case '%':
        case 't':
        case 'n':
            if (!character(s, c == 't' ? '\t' : c == 'n' ? '\n' : '%'))
                return 0;
            continue;
        case 'a':
        case 'A':
            if ((unsigned)t->tm_wday >= 7 || !text(s, days[t->tm_wday], c == 'a'))
                return 0;
            continue;
        case 'b':
        case 'B':
        case 'h':
            if ((unsigned)t->tm_mon >= 12 || !text(s, months[t->tm_mon], c != 'B'))
                return 0;
            continue;
        case 'p':
            if (!text(s, t->tm_hour < 12 ? "AM" : "PM", 0))
                return 0;
            continue;
        case 'z':
        case 'Z':
            if (t->tm_isdst >= 0 && !text(s, c == 'z' ? "+0000" : "UTC", 0))
                return 0;
            continue;
        case 'c':
            part = "%a %b %e %T %Y";
            break;
        case 'x':
        case 'D':
            part = "%m/%d/%y";
            break;
        case 'X':
        case 'T':
            part = "%H:%M:%S";
            break;
        case 'F':
            part = "%Y-%m-%d";
            break;
        case 'r':
            part = "%I:%M:%S %p";
            break;
        case 'R':
            part = "%H:%M";
            break;
        case 'Y':
            value = (long)t->tm_year + 1900;
            width = 4;
            break;
        case 'y':
            value = (t->tm_year % 100 + 100) % 100;
            break;
        case 'C':
            value = floor_div((long)t->tm_year + 1900, 100);
            break;
        case 'm':
            value = (long)t->tm_mon + 1;
            break;
        case 'd':
        case 'e':
            value = t->tm_mday;
            break;
        case 'H':
            value = t->tm_hour;
            break;
        case 'I':
            value = ((long)t->tm_hour + 11) % 12 + 1;
            break;
        case 'M':
            value = t->tm_min;
            break;
        case 'S':
            value = t->tm_sec;
            break;
        case 'j':
            value = (long)t->tm_yday + 1;
            width = 3;
            break;
        case 'w':
            value = t->tm_wday;
            width = 1;
            break;
        case 'u':
            value = t->tm_wday ? t->tm_wday : 7;
            width = 1;
            break;
        case 'U':
            value = ((long)t->tm_yday + 7 - t->tm_wday) / 7;
            break;
        case 'W':
            value = ((long)t->tm_yday + 7 - ((long)t->tm_wday + 6) % 7) / 7;
            break;
        case 'g':
            value = (iso_value(t, 0) % 100 + 100) % 100;
            break;
        case 'G':
            value = iso_value(t, 0);
            width = 4;
            break;
        case 'V':
            value = iso_value(t, 1);
            break;
        default:
            return 0;
        }
        if (part ? !format_date(s, (Cursor){part, NULL}, t) : !digits(s, value, width, c == 'e'))
            return 0;
    }
    return 1;
}
size_t strftime(char *dest, size_t capacity, const char *format, const struct tm *t) {
    if (!capacity)
        return 0;
    DateText s = {dest, NULL, 0, capacity - 1};
    if (!format_date(&s, (Cursor){format, NULL}, t))
        return 0;
    dest[s.used] = 0;
    return s.used;
}
size_t wcsftime(wchar_t *dest, size_t capacity, const wchar_t *format, const struct tm *t) {
    if (!capacity)
        return 0;
    DateText s = {NULL, dest, 0, capacity - 1};
    if (!format_date(&s, (Cursor){NULL, format}, t))
        return 0;
    dest[s.used] = 0;
    return s.used;
}
char *asctime(const struct tm *t) {
    static char buffer[26];
    if (strftime(buffer, sizeof buffer, "%a %b %e %T %Y\n", t) != 25) {
        errno = EOVERFLOW;
        return NULL;
    }
    return buffer;
}
char *ctime(const time_t *clock) {
    struct tm *t = localtime(clock);
    return t ? asctime(t) : NULL;
}
