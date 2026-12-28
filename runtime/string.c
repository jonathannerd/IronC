#include <string.h>
#include <stdint.h>

size_t strlen(const char *s) {
    const char *p = s;
    while (*p)
        ++p;
    return p - s;
}
char *strcpy(char *dst, const char *src) {
    char *p = dst;
    while ((*p++ = *src++) != 0) {}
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
void *memmove(void *dst, const void *src, size_t n) {
    unsigned char *a = dst;
    const unsigned char *b = src;
    if ((uintptr_t)a <= (uintptr_t)b)
        return memcpy(dst, src, n);
    while (n) {
        --n;
        a[n] = b[n];
    }
    return dst;
}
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
