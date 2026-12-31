#include "iron.h"
#include "ratio.h"

long floating_literal(Token *t, int *format, int *se) {
    *se = 0;
    char suffix = tolower((unsigned char)t->s[strlen(t->s) - 1]);
    *format = suffix == 'l' ? 2 : suffix == 'f';
    int ext = *format == 2 && !long_double64;
    int range, missing;
    size_t used = 0;
    unsigned long value =
        parse_ratio(t->s, &used, 0, *format == 1, ext ? se : NULL, &range, &missing);
    const char *end = t->s + used;
    if (!used)
        error(t, "expected digits in floating literal");
    if (missing)
        error(t, "expected exponent");
    if (*format && *end && tolower((unsigned char)*end) == suffix)
        end++;
    if (*end)
        error(t, "invalid floating suffix");
    if (range > 0)
        error(t, "floating literal out of range");
    return value;
}
