#include <ctype.h>
#include <wctype.h>
#ifdef REPORT
#include <unistd.h>
#endif

#define ITEM(k) {#k, is##k, isw##k}
static const struct {
    const char *name;
    int (*narrow)(int);
    int (*wide)(wint_t);
} table[] = {ITEM(alnum), ITEM(alpha), ITEM(blank), ITEM(cntrl), ITEM(digit), ITEM(graph),
             ITEM(lower), ITEM(print), ITEM(punct), ITEM(space), ITEM(upper), ITEM(xdigit)};

int main(void) {
    unsigned result[129][3] = {0};
    if (wctype("") || wctype("ALPHA") || wctrans("upper"))
        return 1;
    wctrans_t up = wctrans("toupper"), low = wctrans("tolower");
    if (!up || !low || up == low)
        return 2;
    for (int i = 0; i < 12; ++i) {
        wctype_t kind = wctype(table[i].name);
        if (!kind)
            return 3;
        for (int j = 0; j <= 128; j++) {
            wint_t c = j == 128 ? WEOF : (wint_t)j;
            int expected = j == 128 ? 0 : !!table[i].narrow(j);
            if (!!table[i].wide(c) != expected || !!iswctype(c, kind) != expected)
                return 4;
            result[j][0] |= (unsigned)expected << i;
        }
    }
    for (int j = 0; j <= 128; j++) {
        wint_t c = j == 128 ? WEOF : (wint_t)j;
        wint_t u = j == 128 ? WEOF : (wint_t)toupper(j);
        wint_t l = j == 128 ? WEOF : (wint_t)tolower(j);
        if (towupper(c) != u || towlower(c) != l || towctrans(c, up) != u || towctrans(c, low) != l)
            return 5;
        result[j][1] = u;
        result[j][2] = l;
    }
#ifdef TARGET_ASCII
    const wint_t outside[] = {128, 255, 0x141, 0x130, 0x10041, 0x1f300, 0x10ffff};
    for (int i = 0; i < 7; i++) {
        wint_t c = outside[i];
        if (towupper(c) != c || towlower(c) != c)
            return 6;
        for (int j = 0; j < 12; j++)
            if (table[j].wide(c) || iswctype(c, wctype(table[j].name)))
                return 7;
    }
#endif
#ifdef REPORT
    if (write(1, result, sizeof result) != (long)sizeof result)
        return 8;
#endif
    return 0;
}
