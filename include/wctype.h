#ifndef _IRON_WCTYPE
#define _IRON_WCTYPE
#include <wchar.h>
#ifdef __APPLE__
typedef unsigned int wctype_t;
typedef int wctrans_t;
#else
typedef unsigned long wctype_t;
typedef const int *wctrans_t;
#endif
int iswalnum(wint_t);
int iswalpha(wint_t);
int iswblank(wint_t);
int iswcntrl(wint_t);
int iswdigit(wint_t);
int iswgraph(wint_t);
int iswlower(wint_t);
int iswprint(wint_t);
int iswpunct(wint_t);
int iswspace(wint_t);
int iswupper(wint_t);
int iswxdigit(wint_t);
wint_t towlower(wint_t);
wint_t towupper(wint_t);
wctype_t wctype(const char *);
int iswctype(wint_t, wctype_t);
wctrans_t wctrans(const char *);
wint_t towctrans(wint_t, wctrans_t);
#endif
