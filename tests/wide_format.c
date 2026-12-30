#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#ifdef REPORT
#include <unistd.h>
#endif

int main(void) {
    char buf[64];
    const wchar_t raw[3] = {L'a', L'b', L'c'};
    int count = -1;
    int n =
        snprintf(buf, sizeof buf, "<%5.3ls>|%-3lc|%n%.*ls", raw, (wint_t)'Q', &count, 2, L"yz!");
    if (n != 14 || count != 12 || strcmp(buf, "<  abc>|Q  |yz"))
        return 1;
    if (snprintf(buf, 5, "%ls%n", L"abcdef", &count) != 6 || count != 6 || strcmp(buf, "abcd"))
        return 2;
    if (snprintf(NULL, 0, "%*ls", -9, L"ok") != 9)
        return 3;
    if (snprintf(buf, sizeof buf, ">%lc<", (wint_t)0) != 3 || memcmp(buf, ">\0<", 4))
        return 4;
    signed char b = -1;
    short h = -1;
    long l = -1;
    long long ll = -1;
    if (snprintf(buf, sizeof buf, "x%hhn %hnno%ln!%lln", &b, &h, &l, &ll) != 5 || b != 1 ||
        h != 2 || l != 4 || ll != 5 || strcmp(buf, "x no!"))
        return 5;
    wchar_t x[16] = {0}, y[16] = {0}, z[4] = {1, 1, 1, 1};
    char tail = 0;
    if (sscanf("  words 123abc!", "%5ls %3l[123]%2lc%n%c", x, y, z, &count, &tail) != 4 ||
        wcscmp(x, L"words") || wcscmp(y, L"123") || z[0] != 'a' || z[1] != 'b' || z[2] != 1 ||
        tail != 'c')
        return 6;
#ifdef REPORT
    // Record the platform library's count separately from the tail check.
    if (write(1, &count, sizeof count) != sizeof count)
        return 14;
#endif
#ifdef TEST_ASCII
    if (count != 13)
        return 15;
#endif
    if (sscanf("skip:a b!", "%*4ls:%8l[^!]%lc", x, z) != 2 || wcscmp(x, L"a b") || z[0] != '!')
        return 7;
    if (sscanf("A", "%lc%lc", z, z + 1) != 1 || z[0] != 'A')
        return 8;
#ifdef TEST_ASCII
    const wchar_t invalid[] = {L'a', 0x1234, 0};
    if (snprintf(buf, sizeof buf, "%.1ls", invalid) != 1 || strcmp(buf, "a"))
        return 9;
    errno = 0;
    if (snprintf(buf, sizeof buf, "%ls", invalid) >= 0 || errno != EILSEQ)
        return 10;
    errno = 0;
    if (snprintf(buf, sizeof buf, "%lc", (wint_t)0x10041) >= 0 || errno != EILSEQ)
        return 11;
    errno = 0;
    if (sscanf("\x80", "%lc", x) != EOF || errno != EILSEQ)
        return 12;
    errno = 0;
    if (sscanf("1:\xff", "%d:%ls", &count, x) != 1 || count != 1 || errno != EILSEQ)
        return 13;
#endif
    return 0;
}
