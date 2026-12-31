#include <wchar.h>
#include <time.h>
#include <string.h>

static int check(struct tm *t, const char *format, const char *want) {
    size_t n = strlen(want);
    char buf[160];
    if (n + 2 > sizeof buf)
        return 1;
    memset(buf, 1, sizeof buf);
    if (strftime(buf, n + 1, format, t) != n || strcmp(buf, want) || buf[n + 1] != 1)
        return 2;
    for (size_t capacity = 0; capacity <= n; ++capacity) {
        buf[capacity] = 1;
        if (strftime(buf, capacity, format, t) || buf[capacity] != 1)
            return 3;
    }
    return 0;
}
static int wide_check(struct tm *t, const wchar_t *format, const wchar_t *want) {
    wchar_t buf[160];
    size_t n = wcslen(want);
    if (n + 2 > sizeof buf / sizeof *buf)
        return 1;
    wmemset(buf, 0x1234, n + 2);
    if (wcsftime(buf, n + 1, format, t) != n || wcscmp(buf, want) || buf[n + 1] != 0x1234)
        return 2;
    for (size_t capacity = 0; capacity <= n; ++capacity) {
        buf[capacity] = 0x1234;
        if (wcsftime(buf, capacity, format, t) || buf[capacity] != 0x1234)
            return 3;
    }
    return 0;
}
int main(void) {
    time_t clock = 0;
    struct tm *t = gmtime(&clock);
    if (!t || check(t, "%c|%x|%X", "Thu Jan  1 00:00:00 1970|01/01/70|00:00:00"))
        return 1;
    if (check(t, "%a %A %b %B %h %C %d %D %e %F",
              "Thu Thursday Jan January Jan 19 01 01/01/70  1 1970-01-01"))
        return 2;
    if (check(t, "%H %I %M %p %r %R %S %T %z %Z %% %t%n",
              "00 12 00 AM 12:00:00 AM 00:00 00 00:00:00 +0000 UTC % \t\n"))
        return 3;
    if (check(t, "%Ec %Od %Oy", "Thu Jan  1 00:00:00 1970 01 70"))
        return 4;
    if (strcmp(asctime(t), "Thu Jan  1 00:00:00 1970\n") ||
        strcmp(ctime(&clock), "Thu Jan  1 00:00:00 1970\n"))
        return 5;
    clock = 1609504496;
    t = localtime(&clock);
    if (check(t, "%F %r %G %g %V %u %w %U %W %j",
              "2021-01-01 12:34:56 PM 2020 20 53 5 5 00 00 001"))
        return 6;
    if (wide_check(t, L"\u0125Y \u03bb %F %r \U0001f680 %G-W%V-%u",
                   L"\u0125Y \u03bb 2021-01-01 12:34:56 PM \U0001f680 2020-W53-5"))
        return 7;
    if (wide_check(t, L"%Ec|%x|%X %Od %Oy %Z %z %% %t%n",
                   L"Fri Jan  1 12:34:56 2021|01/01/21|12:34:56 01 21 UTC +0000 % \t\n"))
        return 8;
    t->tm_isdst = -1;
    if (wide_check(t, L"%z%Z", L"") || wide_check(t, L"", L""))
        return 9;
    return 0;
}
