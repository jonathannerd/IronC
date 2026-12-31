#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#ifdef REPORT
#include <unistd.h>
#endif
static int parse(const wchar_t *text, const wchar_t *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vswscanf(text, fmt, ap);
    va_end(ap);
    return result;
}

int main(void) {
    int count = -1, x = 0;
    char word[8] = {0}, tail = 0;
    wchar_t token[8] = {0}, last = 0;
    double real = 0;
    if (parse(L"  -12 3.125 abc!", L"%d%lf %3s%c", &x, &real, word, &tail) != 4 || x != -12 ||
        real != 3.125 || strcmp(word, "abc") || tail != '!')
        return 1;
    if (swscanf(L"abc Q", L"%3ls %lc", token, &last) != 2 || wcscmp(token, L"abc") || last != 'Q')
        return 2;
    if (swscanf(L"", L"%d", &x) != EOF || swscanf(L"abc", L"%d", &x) != 0 ||
        swscanf(L"42:", L"%d:%d", &x, &count) != 1 || x != 42)
        return 3;
    if (swscanf(L"120% 0123!", L"%*d%% %i%n%c", &x, &count, &tail) != 2 || x != 83 || count != 9 ||
        tail != '!')
        return 4;
#ifdef TEST_WIDE_INPUT
    wchar_t a[12] = {0}, b[12] = {0};
    if (swscanf(L"\u03a9=\u4e00\u4e01\u4e02\u4e03!", L"\u03a9=%l[\u4e00-\u4e02]%lc%n%c", a, &last,
                &count, &tail) != 3 ||
        wcscmp(a, L"\u4e00\u4e01\u4e02") || last != 0x4e03 || count != 6 || tail != '!')
        return 5;
    if (parse(L"\U0001f642--\u03a9]", L"%l[^\u03a9]%2l[]\u03a9]", a, b) != 2 ||
        wcscmp(a, L"\U0001f642--") || wcscmp(b, L"\u03a9]"))
        return 6;
    if (swscanf(L"\u0100\u0300x", L"%2l[\x01-\x7fffffff]%lc", a, &last) != 2 ||
        wcscmp(a, L"\u0100\u0300") || last != 'x')
        return 7;
    if (swscanf(L"\u0131", L"%i", &x) != 0 || swscanf(L"\u0120a", L"%ls", a) != 1 ||
        wcscmp(a, L"\u0120a"))
        return 8;
    errno = 0;
    if (swscanf(L"\u03a9", L"%c", &tail) != EOF || errno != EILSEQ)
        return 9;
    errno = 0;
    if (swscanf(L"42:\u03a9", L"%d:%s", &x, word) != 1 || x != 42 || errno != EILSEQ)
        return 10;
    if (swscanf(L"a", L"%2lc", a) != EOF || swscanf(L"x", L"%l[abc]", a) != 0)
        return 11;
#endif
    for (int i = 0; i < 256; i++) {
        wchar_t line[64];
        long long value = 0;
        unsigned number = 0;
        if (swprintf(line, 64, L"%lld|%08x|%.3f!", (long long)i * 123456789 - 20000000000LL,
                     0xffffffffU - i, (i - 128) / 8.0) < 0)
            return 12;
        if (parse(line, L"%lld|%x|%lf%n%lc", &value, &number, &real, &count, &last) != 4 ||
            value != (long long)i * 123456789 - 20000000000LL || number != 0xffffffffU - i ||
            real != (i - 128) / 8.0 || last != L'!' || (size_t)count + 1 != wcslen(line))
            return 13;
#ifdef REPORT
        long long row[4] = {value, number, (long long)(real * 8), count};
        if (write(1, row, sizeof row) != sizeof row)
            return 14;
#endif
    }
    return 0;
}
