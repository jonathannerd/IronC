#include <string.h>
#include <wchar.h>
#include <stdint.h>

#ifndef IRON_ASM_STRING
size_t strlen(const char *s) {
    const char *p = s;
    while (*p)
        ++p;
    return p - s;
}
#endif
char *strcpy(char *dst, const char *src) {
    char *p = dst;
    while ((*p++ = *src++) != 0) {
    }
    return dst;
}
char *strchr(const char *s, int c) {
    while (*s && *s != (char)c)
        ++s;
    return *s == (char)c ? (char *)s : NULL;
}
char *strrchr(const char *s, int c) {
    const char *last = NULL;
    do {
        if (*s == (char)c)
            last = s;
    } while (*s++);
    return (char *)last;
}
#ifndef IRON_ASM_STRING
int strncmp(const char *a, const char *b, size_t n) {
    while (n && *a && *a == *b) {
        --n;
        ++a;
        ++b;
    }
    return n ? (unsigned char)*a - (unsigned char)*b : 0;
}
int strcmp(const char *a, const char *b) {
    return strncmp(a, b, SIZE_MAX);
}
void *memcpy(void *dst, const void *src, size_t n) {
    unsigned char *a = dst;
    const unsigned char *b = src;
    for (size_t i = 0; i < n; ++i)
        a[i] = b[i];
    return dst;
}
#endif
void *memmove(void *dst, const void *src, size_t n) {
    unsigned char *a = dst;
    const unsigned char *b = src;
    if (a == b || !n)
        return dst;
    if ((uintptr_t)a < (uintptr_t)b) {
#ifdef IRON_ASM_STRING
        extern void *__iron_forward_copy(void *, const void *, size_t);
        return __iron_forward_copy(dst, src, n);
#else
        for (size_t i = 0; i < n; i++)
            a[i] = b[i];
        return dst;
#endif
    }
    while (n) {
        --n;
        a[n] = b[n];
    }
    return dst;
}
#ifndef IRON_ASM_STRING
int memcmp(const void *left, const void *right, size_t n) {
    const unsigned char *a = left, *b = right;
    for (size_t i = 0; i < n; ++i)
        if (a[i] != b[i])
            return a[i] - b[i];
    return 0;
}
void *memset(void *dst, int value, size_t n) {
    unsigned char *a = dst;
    for (size_t i = 0; i < n; ++i)
        a[i] = (unsigned char)value;
    return dst;
}
#endif
void *memchr(const void *ptr, int c, size_t n) {
    const unsigned char *p = ptr;
    for (size_t i = 0; i < n; i++)
        if (p[i] == (unsigned char)c)
            return (void *)(p + i);
    return NULL;
}
size_t strspn(const char *s, const char *accept) {
    size_t i = 0;
    while (s[i] && strchr(accept, s[i]))
        i++;
    return i;
}
size_t strcspn(const char *s, const char *reject) {
    size_t i = 0;
    while (s[i] && !strchr(reject, s[i]))
        i++;
    return i;
}
char *strpbrk(const char *s, const char *accept) {
    s += strcspn(s, accept);
    return *s ? (char *)s : NULL;
}
char *strstr(const char *s, const char *needle) {
    size_t n = strlen(needle);
    if (!n)
        return (char *)s;
    for (; *s; s++)
        if (!strncmp(s, needle, n))
            return (char *)s;
    return NULL;
}
char *strncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    while (i < n && src[i]) {
        dst[i] = src[i];
        i++;
    }
    while (i < n)
        dst[i++] = 0;
    return dst;
}
char *strcat(char *dst, const char *src) {
    strcpy(dst + strlen(dst), src);
    return dst;
}

size_t wcslen(const wchar_t *s) {
    const wchar_t *p = s;
    while (*p)
        p++;
    return p - s;
}
int wcscmp(const wchar_t *a, const wchar_t *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (*a > *b) - (*a < *b);
}

char *strncat(char *dst, const char *src, size_t n) {
    char *end = dst + strlen(dst);
    while (n && *src) {
        *end++ = *src++;
        n--;
    }
    *end = 0;
    return dst;
}
char *strtok(char *s, const char *delimiters) {
    static char *next;
    if (!s)
        s = next;
    if (!s)
        return NULL;
    s += strspn(s, delimiters);
    next = strpbrk(s, delimiters);
    if (next)
        *next++ = 0;
    return *s ? s : NULL;
}
// In the C locale the identity transform has the same ordering as strcoll.
size_t strxfrm(char *dst, const char *src, size_t n) {
    size_t len = strlen(src);
    if (len < n)
        memcpy(dst, src, len + 1);
    return len;
}

wchar_t *wmemcpy(wchar_t *dst, const wchar_t *src, size_t n) {
    return memcpy(dst, src, n * sizeof *dst);
}
wchar_t *wmemmove(wchar_t *dst, const wchar_t *src, size_t n) {
    return memmove(dst, src, n * sizeof *dst);
}
wchar_t *wmemset(wchar_t *dst, wchar_t c, size_t n) {
    for (size_t i = 0; i < n; i++)
        dst[i] = c;
    return dst;
}
wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (s[i] == c)
            return (wchar_t *)(s + i);
    return NULL;
}
int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n) {
    // Compare full signed code units. Byte order differs on little endian
    // and a subtraction could overflow at the ends of wchar_t's range.
    for (size_t i = 0; i < n; i++)
        if (a[i] != b[i])
            return a[i] > b[i] ? 1 : -1;
    return 0;
}
wchar_t *wcscpy(wchar_t *dst, const wchar_t *src) {
    return wmemcpy(dst, src, wcslen(src) + 1);
}
wchar_t *wcsncpy(wchar_t *dst, const wchar_t *src, size_t n) {
    size_t i = 0;
    while (i < n && src[i]) {
        dst[i] = src[i];
        i++;
    }
    wmemset(dst + i, 0, n - i);
    return dst;
}
wchar_t *wcscat(wchar_t *dst, const wchar_t *src) {
    wcscpy(dst + wcslen(dst), src);
    return dst;
}
wchar_t *wcsncat(wchar_t *dst, const wchar_t *src, size_t n) {
    wchar_t *end = dst + wcslen(dst);
    while (n && *src) {
        *end++ = *src++;
        n--;
    }
    *end = 0;
    return dst;
}
int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n) {
    while (n && *a && *a == *b) {
        ++a;
        ++b;
        --n;
    }
    return n ? (*a > *b) - (*a < *b) : 0;
}
int wcscoll(const wchar_t *a, const wchar_t *b) {
    return wcscmp(a, b);
}
size_t wcsxfrm(wchar_t *dst, const wchar_t *src, size_t n) {
    size_t len = wcslen(src);
    if (len < n)
        wmemcpy(dst, src, len + 1);
    return len;
}
wchar_t *wcschr(const wchar_t *s, wchar_t c) {
    while (*s && *s != c)
        s++;
    return *s == c ? (wchar_t *)s : NULL;
}
wchar_t *wcsrchr(const wchar_t *s, wchar_t c) {
    const wchar_t *last = NULL;
    do {
        if (*s == c)
            last = s;
    } while (*s++);
    return (wchar_t *)last;
}
size_t wcsspn(const wchar_t *s, const wchar_t *accept) {
    size_t i = 0;
    while (s[i] && wcschr(accept, s[i]))
        i++;
    return i;
}
size_t wcscspn(const wchar_t *s, const wchar_t *reject) {
    size_t i = 0;
    while (s[i] && !wcschr(reject, s[i]))
        i++;
    return i;
}
wchar_t *wcspbrk(const wchar_t *s, const wchar_t *accept) {
    s += wcscspn(s, accept);
    return *s ? (wchar_t *)s : NULL;
}
wchar_t *wcsstr(const wchar_t *s, const wchar_t *needle) {
    size_t n = wcslen(needle);
    if (!n)
        return (wchar_t *)s;
    for (; *s; s++)
        if (!wcsncmp(s, needle, n))
            return (wchar_t *)s;
    return NULL;
}
wchar_t *wcstok(wchar_t *s, const wchar_t *delimiters, wchar_t **state) {
    if (!s)
        s = *state;
    if (!s)
        return NULL;
    s += wcsspn(s, delimiters);
    *state = wcspbrk(s, delimiters);
    if (*state)
        *(*state)++ = 0;
    return *s ? s : NULL;
}
