#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <wchar.h>
#ifdef REPORT
#include <unistd.h>
#endif

static int render(wchar_t *out, size_t size, const wchar_t *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vswprintf(out, size, fmt, ap);
    va_end(ap);
    return result;
}

int main(void) {
    wchar_t out[96];
    int count = -1;
    const wchar_t raw[] = {L'A', L'B', L'C'};
    if (render(out, 96, L"%5.3ls|%-3c|%ls%n|%+04d", raw, 'Q', L"ok", &count, 42) != 17 ||
        count != 12 || wcscmp(out, L"  ABC|Q  |ok|+042"))
        return 1;
    if (swprintf(out, 96, L"%s / %lc / %%", "ascii", (wint_t)'x') != 13 ||
        wcscmp(out, L"ascii / x / %"))
        return 2;
    wmemset(out, 9, 96);
    if (swprintf(out, 96, L"[%lc]%n", (wint_t)0, &count) != 3 || count != 3 ||
        out[0] != '[' || out[1] != 0)
        return 3;
#ifdef REPORT
    // Compare the platform result separately. Some libraries stop
    // copying at the embedded zero despite reporting the full count.
    if (write(1, out, 4 * sizeof *out) != 4 * sizeof *out)
        return 15;
#endif
#ifdef TEST_WIDE_OUTPUT
    if (out[2] != ']' || out[3] != 0)
        return 16;
#endif
    if (swprintf(out, 4, L"abc") != 3 || wcscmp(out, L"abc"))
        return 4;
    if (swprintf(out, 1, L"%.0s", "ignored") != 0 || out[0] != 0)
        return 5;
#ifdef TEST_WIDE_OUTPUT
    // Wide units are never routed through the ASCII byte encoder.
    if (render(out, 96, L"\u03a9%lc|%3.2ls%n", (wint_t)0x1f642, L"\u4e00\u4e8c!", &count) != 6 ||
        count != 6 || wcscmp(out, L"\u03a9\U0001f642| \u4e00\u4e8c"))
        return 6;
    wmemset(out, 12345, 96);
    if (swprintf(out, 0, L"abc") >= 0 || out[0] != 12345)
        return 7;
    for (int i = 1; i <= 8; i++) {
        wmemset(out, 12345, 96);
        if (render(out + 1, i, L"%08x", 0x1234u) >= 0 || out[0] != 12345 || out[i + 1] != 12345 ||
            out[i] != 0 || wmemcmp(out + 1, L"00001234", i - 1))
            return 8;
    }
    if (swprintf(out, 4, L"%*s", INT_MAX, "x") >= 0 || wcscmp(out, L"   "))
        return 9;
    errno = 0;
    if (swprintf(out, 96, L"%s", "ab\x80") >= 0 || errno != EILSEQ)
        return 10;
    if (swprintf(out, 96, L"%.2s", "ab\x80") != 2 || wcscmp(out, L"ab"))
        return 11;
    errno = 0;
    if (swprintf(out, 96, L"%c", 255) >= 0 || errno != EILSEQ)
        return 12;
#endif
    for (int i = 0; i < 256; i++) {
        wmemset(out, 0, 96);
        int width = i % 19 - 9, precision = i % 8;
        int n = render(out, 96, L"%+08d|%#llx|%*.*s|%-6.4ls|%.3f|%lc%n", i * 317 - 4200,
                       0xffffffff00000000ULL + i, width, precision, "narrow", L"wider",
                       (i - 128) / 8.0, (wint_t)('A' + i % 26), &count);
        if (n <= 0 || n != count || (size_t)n != wcslen(out))
            return 13;
#ifdef REPORT
        if (write(1, out, sizeof out) != sizeof out)
            return 14;
#endif
    }
    return 0;
}
