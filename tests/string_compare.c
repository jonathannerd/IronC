// Emit whole result vectors, including every code unit after bounded
// copies and overlapping moves. Reference and candidate start identically.
#include <string.h>
#include <wchar.h>
#include <unistd.h>

static unsigned state = 20261230;
static unsigned sample(unsigned bound) {
    state = state * 1664525u + 1013904223u;
    return (state >> 8) % bound;
}
static int sign(int x) {
    return (x > 0) - (x < 0);
}
static int offset(const wchar_t *s, const wchar_t *p) {
    return p ? p - s : -1;
}
static void fill(wchar_t *s, char *narrow, int n) {
    static const wchar_t letters[] = {1, 'x', 'X', 0xff, 0x100, 0x3a9, 0x52d5, 0x1f344};
    for (int i = 0; i < n; i++) {
        int v = sample(8);
        s[i] = letters[v];
        narrow[i] = 'a' + v;
    }
    s[n] = narrow[n] = 0;
}
int main(void) {
    for (int row = 0; row < 512; row++) {
        wchar_t a[32] = {0}, b[32] = {0}, buffer[64];
        char s[32], t[32], text[64] = {0};
        int n = sample(32), m = sample(10);
        fill(a, s, n);
        fill(b, t, m);
        unsigned length = sample(32);
        wchar_t c = a[sample(n + 1)];
        int result[272] = {0};
        result[0] = wcslen(a);
        result[1] = wcsspn(a, b);
        result[2] = wcscspn(a, b);
        result[3] = offset(a, wcspbrk(a, b));
        result[4] = offset(a, wcschr(a, c));
        result[5] = offset(a, wcsrchr(a, c));
        result[6] = offset(a, wcsstr(a, b));
        result[7] = offset(a, wmemchr(a, c, length));
        result[8] = sign(wcsncmp(a, b, length));
        result[9] = sign(wcscmp(a, b));
        result[10] = sign(wmemcmp(a, b, length));
        result[11] = strspn(s, t);
        result[12] = strcspn(s, t);
        char *p = strstr(s, t);
        result[13] = p ? p - s : -1;
        result[14] = sign(strncmp(s, t, length));
        result[15] = sign(strcmp(s, t));

        wmemset(buffer, 0x1234, 64);
        wcsncpy(buffer, a, length);
        for (int i = 0; i < 64; i++)
            result[16 + i] = buffer[i];
        wcscpy(buffer, a);
        wcsncat(buffer, b, length);
        for (int i = 0; i < 64; i++)
            result[80 + i] = buffer[i];
        unsigned from = sample(32), to = sample(32);
        wmemmove(buffer + to, buffer + from, length);
        for (int i = 0; i < 64; i++)
            result[144 + i] = buffer[i];
        strcpy(text, s);
        strncat(text, t, length);
        for (int i = 0; i < 64; i++)
            result[208 + i] = text[i];
        if (write(1, result, sizeof result) != (long)sizeof result)
            return 1;
    }
    return 0;
}
