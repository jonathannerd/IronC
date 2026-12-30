#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#ifdef TEST_UCHAR
#include <uchar.h>
#endif

int main(void) {
    mbstate_t st = {0};
    if (!mbsinit(&st) || !mbsinit(NULL) || MB_CUR_MAX != 1 || MB_LEN_MAX < MB_CUR_MAX)
        return 1;
    if (btowc(EOF) != WEOF || wctob(WEOF) != EOF)
        return 2;
    if (mbtowc(NULL, NULL, 0) || mblen(NULL, 0) || wctomb(NULL, 'A') ||
        mbrtowc(NULL, NULL, 0, &st) || mbrlen(NULL, 0, &st) || wcrtomb(NULL, 'A', &st) != 1)
        return 3;
    for (int i = 0; i < 128; i++) {
        char input[2] = {(char)i, 0}, output[2] = {'!', '?'};
        wchar_t x = 999;
        int size = i != 0;
        if (btowc(i) != (wint_t)i || wctob(i) != i || mblen(input, 1) != size ||
            mbtowc(&x, input, 1) != size || x != i || wctomb(output, x) != 1 || output[0] != i ||
            output[1] != '?')
            return 4;
        x = 999;
        if (mbrtowc(&x, input, 0, &st) != (size_t)-2 || mbrlen(input, 1, &st) != (size_t)size ||
            mbrtowc(&x, input, 1, &st) != (size_t)size || x != i || wcrtomb(output, x, &st) != 1 ||
            output[0] != i || !mbsinit(&st))
            return 5;
#ifdef TEST_UCHAR
        char16_t u = 999;
        char32_t v = 999;
        if (mbrtoc16(&u, input, 1, &st) != (size_t)size || u != (unsigned)i ||
            mbrtoc32(&v, input, 1, &st) != (size_t)size || v != (unsigned)i ||
            c16rtomb(output, u, &st) != 1 || output[0] != i || c32rtomb(output, v, &st) != 1 ||
            output[0] != i)
            return 6;
#endif
    }
    const char *text = "IRon";
    const wchar_t *wide = L"IRon";
    char a[6] = {'?', '?', '?', '?', '?', '?'};
    wchar_t b[6] = {1, 1, 1, 1, 1, 1};
    for (int cap = 0; cap <= 5; cap++) {
        const char *p = text;
        const wchar_t *q = wide;
        if (mbsrtowcs(NULL, &p, 0, &st) != 4 || p != text || wcsrtombs(NULL, &q, 0, &st) != 4 ||
            q != wide)
            return 7;
        size_t count = cap > 4 ? 4 : cap;
        if (mbsrtowcs(b, &p, cap, &st) != count || wcsrtombs(a, &q, cap, &st) != count ||
            p != (cap < 5 ? text + cap : NULL) || q != (cap < 5 ? wide + cap : NULL))
            return 8;
        if (cap < 5 && (mbsrtowcs(b + cap, &p, 5 - cap, &st) != 4 - count ||
                        wcsrtombs(a + cap, &q, 5 - cap, &st) != 4 - count || p || q))
            return 9;
        for (int j = 0; j < 5; j++)
            if (a[j] != text[j] || b[j] != wide[j])
                return 10;
    }
    if (a[5] != '?' || b[5] != 1 || mbstowcs(b, text, 5) != 4 || wcstombs(a, wide, 5) != 4)
        return 11;
#ifdef TEST_UCHAR
    if (sizeof(mbstate_t) != 8 || _Alignof(mbstate_t) != 4)
        return 12;
    for (int i = 128; i < 256; i++) {
        const char input[] = {'A', (char)i, 0};
        const wchar_t other[] = {L'A', i, 0};
        const char *p = input;
        const wchar_t *q = other;
        if (btowc(i) != WEOF || wctob(i) != EOF)
            return 13;
        mbstate_t st1 = {0}, st2 = {0};
        errno = 0;
        if (mbsrtowcs(b, &p, 3, &st1) != (size_t)-1 || errno != EILSEQ || p != input + 1 ||
            b[0] != 'A')
            return 14;
        errno = 0;
        if (wcsrtombs(a, &q, 3, &st2) != (size_t)-1 || errno != EILSEQ || q != other + 1 ||
            a[0] != 'A')
            return 15;
        errno = 0;
        if (mbrtoc32(NULL, input + 1, 1, NULL) != (size_t)-1 || errno != EILSEQ)
            return 16;
        errno = 0;
        if (c16rtomb(a, i, NULL) != (size_t)-1 || errno != EILSEQ)
            return 17;
    }
    if (c32rtomb(a, 0x10041, NULL) != (size_t)-1 || wcrtomb(a, -1, NULL) != (size_t)-1)
        return 18;
#endif
    return 0;
}
