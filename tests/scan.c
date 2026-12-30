#include <limits.h>
#include <inttypes.h>
#include <float.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int string_scan(const char *s, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsscanf(s, fmt, ap);
    va_end(ap);
    return n;
}
static int file_scan(FILE *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vfscanf(f, fmt, ap);
    va_end(ap);
    return n;
}
int main(void) {
    int d, n = -1, i, j;
    unsigned u, h, o;
    if (sscanf(" -42 075 0Xac 99 ff 77!", "%d %i %i %u %x %o%n", &d, &i, &j, &u, &h, &o, &n) != 6 ||
        d != -42 || i != 61 || j != 172 || u != 99 || h != 255 || o != 63 || n != 22)
        return 1;
    signed char byte;
    unsigned short word;
    long long a;
    unsigned long long b;
    intmax_t k;
    size_t size;
    ptrdiff_t diff;
    if (string_scan("-128 65535 -9223372036854775808 18446744073709551615 -31 2048 -5",
                    "%hhd%hu%lld%llu%jd%zu%td", &byte, &word, &a, &b, &k, &size, &diff) != 7 ||
        byte != -128 || word != 65535 || a != LLONG_MIN || b != ULLONG_MAX || k != -31 ||
        size != 2048 || diff != -5)
        return 2;
    char name[9], label[12], rest[12], bytes[4] = "abc";
    if (sscanf("id=abc_4:12345%: end!", "id=%8[a-z_0-9]:%*2u%3d%%: %11[^!]%c", name, &i, rest,
               bytes) != 4 ||
        strcmp(name, "abc_4") || i != 345 || strcmp(rest, "end") || bytes[0] != '!' ||
        bytes[1] != 'b')
        return 3;
    if (sscanf(" ]-] a b", " %3[]-]%2c %1s", label, bytes, name) != 3 || strcmp(label, "]-]") ||
        memcmp(bytes, " a", 2) || bytes[2] != 'c' || strcmp(name, "b"))
        return 4;
    if (sscanf("", "%d", &i) != EOF || sscanf("   ", "%s", name) != EOF || sscanf("x", "%d", &i) ||
        sscanf("15 x", "%d %d", &i, &j) != 1 || i != 15)
        return 5;
    float f;
    double g;
    long double ld;
    if (sscanf(" -12.5ft:0x1.8p+2/2.5e-1!", "%fft:%la/%Le%c", &f, &g, &ld, bytes) != 4 ||
        f != -12.5f || g != 6.0 || ld != 0.25L || bytes[0] != '!')
        return 6;
    if (sscanf("infinity NaN", "%f %lf", &f, &g) != 2 || !(f > FLT_MAX) || g == g)
        return 7;
    char big[512];
    memset(big, '0', 500);
    strcpy(big + 500, "42.5;");
    if (sscanf(big, "%lf%n", &g, &n) != 1 || g != 42.5 || n != 504)
        return 8;
    FILE *fp = tmpfile();
    if (!fp || fputs("42! 0x2a;12.5ft,01234", fp) < 0)
        return 9;
    rewind(fp);
    if (fscanf(fp, "%d", &d) != 1 || d != 42 || ftell(fp) != 2 || getc(fp) != '!')
        return 10;
    if (fscanf(fp, "%iX", &i) != 1 || i != 42 || getc(fp) != ';')
        return 11;
    if (file_scan(fp, "%f%2s,%3i%n", &f, name, &i, &n) != 3 || f != 12.5f || strcmp(name, "ft") ||
        i != 10 || n != 10)
        return 12;
    if (fscanf(fp, "%2d", &i) != 1 || i != 34 || fscanf(fp, "%d", &j) != EOF || !feof(fp))
        return 13;
    if (fclose(fp))
        return 14;
    return 0;
}
