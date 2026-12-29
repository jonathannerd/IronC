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
