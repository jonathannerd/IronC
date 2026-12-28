#ifndef _IRON_LOCALE
#define _IRON_LOCALE
#ifdef __APPLE__
#define LC_ALL 0
#define LC_COLLATE 1
#define LC_CTYPE 2
#define LC_MONETARY 3
#define LC_NUMERIC 4
#define LC_TIME 5
#else
#define LC_ALL 6
#define LC_COLLATE 3
#define LC_CTYPE 0
#define LC_MONETARY 4
#define LC_NUMERIC 1
#define LC_TIME 2
#endif
struct lconv {
    char *decimal_point;
    char *thousands_sep;
    char *grouping;
};
struct lconv *localeconv(void);
char *setlocale(int, const char *);
#endif
