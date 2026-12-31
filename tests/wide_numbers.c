#include <errno.h>
#include <wchar.h>

int main(void) {
    wchar_t *end;
    const wchar_t *text = L" \t-0x1.5p+5!";
    if (wcstod(text, &end) != -42 || end != text + 11 || *end != '!')
        return 1;
    text = L" \t+.xyz";
    if (wcstof(text, &end) != 0 || end != text)
        return 2;
    text = L"15e+?";
    if (wcstold(text, &end) != 15 || end != text + 2)
        return 3;
    if (wcstold(L"0x1.0000000000000002p0", 0) - 1 != 0x1p-63L)
        return 4;
    if (wcstof(L"1.000000059604644775390625", 0) != 1.0f ||
        wcstof(L"1.000000059604644775390626", 0) != 0x1.000002p0f)
        return 5;
    text = L" -NaN(payload_42)!";
    double n = wcstod(text, &end);
    if (n == n || *end != '!')
        return 6;
    text = L"-InfINITY?";
    if (wcstod(text, &end) > -1e308 || *end != '?')
        return 7;
    errno = 0;
    if (wcstof(L"1e-99999!", &end) != 0 || errno != ERANGE || *end != '!')
        return 8;
    errno = 0;
    if (wcstold(L"1e99999!", &end) < 1e4930L || errno != ERANGE || *end != '!')
        return 9;
    // The final significant digit is beyond the retained precision.
    // It moves the exact value from a midpoint to just above it.
    static wchar_t big[14001];
    wcscpy(big, L"1.000000059604644775390625");
    wmemset(big + wcslen(big), L'0', 13998 - wcslen(big));
    big[13998] = '1';
    big[13999] = '!';
    if (wcstof(big, &end) != 0x1.000002p0f || end != big + 13999)
        return 10;
#ifdef TEST_ASCII
    // A non-ASCII wide unit can resemble a digit, space, exponent or
    // decimal point when truncated to its low byte.
    text = L"42\u0131";
    if (wcstod(text, &end) != 42 || end != text + 2)
        return 11;
    text = L"\u0120"
           L"42";
    if (wcstof(text, &end) != 0 || end != text)
        return 12;
    text = L"12\u0165"
           L"2";
    if (wcstold(text, &end) != 12 || end != text + 2)
        return 13;
    text = L"0x1\u012e"
           L"2p3";
    if (wcstod(text, &end) != 1 || end != text + 3)
        return 14;
    text = L"nan(x\u0129";
    n = wcstod(text, &end);
    if (n == n || end != text + 3)
        return 15;
#endif
    return 0;
}
