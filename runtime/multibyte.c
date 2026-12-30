// The freestanding C locale has a stateless one-byte ASCII encoding.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <uchar.h>
#include <wchar.h>

size_t __ctype_get_mb_cur_max(void) {
    return 1;
}
int mbsinit(const mbstate_t *state) {
    // Every reachable state is initial, including after a zero-byte read.
    (void)state;
    return 1;
}
wint_t btowc(int c) {
    return (unsigned)c < 128 ? (wint_t)c : WEOF;
}
int wctob(wint_t c) {
    return (unsigned)c < 128 ? (int)c : EOF;
}
static size_t invalid(void) {
    errno = EILSEQ;
    return (size_t)-1;
}
size_t mbrtowc(wchar_t *out, const char *s, size_t n, mbstate_t *state) {
    (void)state;
    if (!s)
        return 0;
    if (!n)
        return (size_t)-2;
    unsigned char c = *s;
    if (c >= 128)
        return invalid();
    if (out)
        *out = c;
    return c != 0;
}
size_t mbrlen(const char *s, size_t n, mbstate_t *state) {
    return mbrtowc(NULL, s, n, state);
}
static size_t encode(char *dst, unsigned c) {
    if (dst) {
        if (c >= 128)
            return invalid();
        *dst = c;
    }
    return 1;
}
size_t wcrtomb(char *dst, wchar_t c, mbstate_t *state) {
    (void)state;
    return encode(dst, c);
}

// In counting mode ignore the capacity, including zero, and leave the
// source pointer untouched. Otherwise point at the first unconsumed unit,
// setting it to null only after actually writing the terminator.
size_t mbsrtowcs(wchar_t *dst, const char **src, size_t n, mbstate_t *state) {
    (void)state;
    const char *s = *src;
    size_t i = 0;
    while (!dst || i < n) {
        unsigned char c = s[i];
        if (c >= 128) {
            if (dst)
                *src = s + i;
            return invalid();
        }
        if (dst)
            dst[i] = c;
        if (!c) {
            if (dst)
                *src = NULL;
            return i;
        }
        i++;
    }
    *src = s + i;
    return i;
}
size_t wcsrtombs(char *dst, const wchar_t **src, size_t n, mbstate_t *state) {
    (void)state;
    const wchar_t *s = *src;
    size_t i = 0;
    while (!dst || i < n) {
        unsigned c = s[i];
        if (c >= 128) {
            if (dst)
                *src = s + i;
            return invalid();
        }
        if (dst)
            dst[i] = c;
        if (!c) {
            if (dst)
                *src = NULL;
            return i;
        }
        i++;
    }
    *src = s + i;
    return i;
}
int mbtowc(wchar_t *out, const char *s, size_t n) {
    size_t count = mbrtowc(out, s, n, NULL);
    return count > 1 ? -1 : (int)count;
}
int mblen(const char *s, size_t n) {
    return mbtowc(NULL, s, n);
}
int wctomb(char *out, wchar_t c) {
    return out ? (int)wcrtomb(out, c, NULL) : 0;
}
size_t mbstowcs(wchar_t *dst, const char *src, size_t n) {
    return mbsrtowcs(dst, &src, n, NULL);
}
size_t wcstombs(char *dst, const wchar_t *src, size_t n) {
    return wcsrtombs(dst, &src, n, NULL);
}

size_t mbrtoc16(char16_t *out, const char *s, size_t n, mbstate_t *state) {
    wchar_t c;
    size_t count = mbrtowc(&c, s, n, state);
    if (out && s && count <= 1)
        *out = c;
    return count;
}
size_t mbrtoc32(char32_t *out, const char *s, size_t n, mbstate_t *state) {
    wchar_t c;
    size_t count = mbrtowc(&c, s, n, state);
    if (out && s && count <= 1)
        *out = c;
    return count;
}
size_t c16rtomb(char *out, char16_t c, mbstate_t *state) {
    (void)state;
    return encode(out, c);
}
size_t c32rtomb(char *out, char32_t c, mbstate_t *state) {
    (void)state;
    return encode(out, c);
}
