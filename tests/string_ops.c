#include <string.h>
#include <wchar.h>

int main(void) {
    char t[32] = "a";
    const char part[2] = {'b', 'c'};
    if (strncat(t, part, 2) != t || strcmp(t, "abc"))
        return 1;
    if (strncat(t, "x", 0) != t || strcmp(t, "abc"))
        return 2;
    char field[] = ",,red,blue:green::";
    if (strcmp(strtok(field, ","), "red") || strcmp(strtok(NULL, ":"), "blue") ||
        strcmp(strtok(NULL, ":"), "green") || strtok(NULL, ":"))
        return 3;
    if (strxfrm(NULL, "abc", 0) != 3 || strxfrm(t, "abc", 4) != 3 || strcmp(t, "abc"))
        return 4;
    wchar_t w[16];
    const wchar_t a[] = {1, 0, 0x101, 2, 0x101, 0};
    if (wmemset(w, 0x3042, 16) != w || wmemcpy(w, a, 6) != w || w[6] != 0x3042)
        return 5;
    if (wmemchr(w, 0x101, 6) != w + 2 || wmemchr(w, 0x101, 2) || wmemchr(w, 1, 0))
        return 6;
    if (wmemmove(w + 1, w, 6) != w + 1 || wmemcmp(w + 1, a, 6) || wmemmove(w, w + 1, 6) != w ||
        wmemcmp(w, a, 6))
        return 7;
    wchar_t large[] = {WCHAR_MAX}, small[] = {WCHAR_MIN};
    if (wmemcmp(large, small, 1) <= 0 || wmemcmp(small, large, 1) >= 0 ||
        wmemcmp(L"\x100", L"\xff", 1) <= 0)
        return 8;
    if (wcsncpy(w, L"xy", 6) != w || w[1] != 'y' || w[2] || w[5])
        return 9;
    w[2] = '!';
    if (wcsncpy(w, L"abc", 2) != w || w[2] != '!' || wcsncmp(w, L"ab", 2))
        return 10;
    if (wcscpy(w, L"動") != w || wcscat(w, L"物") != w || wcsncat(w, L"猫犬", 1) != w ||
        wcscmp(w, L"動物猫") || wcslen(w) != 3)
        return 11;
    if (wcschr(w, 0) != w + 3 || wcsrchr(w, 0) != w + 3 || wcschr(w, L'魚') ||
        wcsrchr(w, L'物') != w + 1 || wcsstr(w, L"物猫") != w + 1 || wcsstr(w, L"") != w)
        return 12;
    if (wcsspn(w, L"物動") != 2 || wcscspn(w, L"犬猫") != 2 || wcspbrk(w, L"犬猫") != w + 2 ||
        wcspbrk(w, L""))
        return 13;
    wchar_t first[] = L",,one,two:", second[] = L"a;b;c", *p = NULL, *q = NULL;
    if (wcscmp(wcstok(first, L",", &p), L"one") || wcscmp(wcstok(second, L";", &q), L"a") ||
        wcscmp(wcstok(NULL, L":", &p), L"two") || wcscmp(wcstok(NULL, L";", &q), L"b") ||
        wcstok(NULL, L":", &p) || wcscmp(wcstok(NULL, L";", &q), L"c") || wcstok(NULL, L";", &q))
        return 14;
    if (wcsxfrm(NULL, L"abc", 0) != 3 || wcsxfrm(w, L"abc", 4) != 3 || wcscmp(w, L"abc") ||
        wcscoll(w, L"abd") >= 0)
        return 15;
    return 0;
}
