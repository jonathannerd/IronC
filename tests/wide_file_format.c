#include <stdarg.h>
#include <wchar.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>

static int send(FILE *f, const wchar_t *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = f ? vfwprintf(f, fmt, args) : vwprintf(fmt, args);
    va_end(args);
    return n;
}
static int receive(FILE *f, const wchar_t *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = f ? vfwscanf(f, fmt, args) : vwscanf(fmt, args);
    va_end(args);
    return n;
}
int main(void) {
    FILE *f = tmpfile();
    char buffer[17];
    if (!f || setvbuf(f, buffer, _IOFBF, sizeof buffer) || fwide(f, 0))
        return 1;
    for (int j = 0; j < 128; j++) {
        int n = -1;
        int length = fwprintf(f, L"%04d %ls %s %+.2f%n!\n", j, L"row", "abc", 0.25 * j, &n);
        if (length != n + 2)
            return 2;
    }
    if (fwide(f, 0) <= 0 || send(f, L"%300ls%lcZ", L"X", (wint_t)0) != 302)
        return 3;
    if (fflush(f) || fseek(f, 0, SEEK_SET) || ferror(f))
        return 15;
    for (int j = 0; j < 128; j++) {
        int n = -1, id = -1;
        wchar_t tag[4] = {0, 0, 0, L'?'};
        // Keep space for the extra null written by affected hosted libcs
        // (glibc BZ 34989). The C-locale result must still end at byte 3.
        char key[5] = {0, 0, 0, '?', '?'};
        double value = -1;
        int fields = fwscanf(f, L"%d %3ls %3s %lf%n", &id, tag, key, &value, &n);
        if (fields != 4 || id != j || tag[3] || wcscmp(tag, L"row") || key[3] ||
            strcmp(key, "abc") || value != 0.25 * j) {
            fprintf(stderr, "row %d: fields=%d id=%d tag=%d/%d/%d key=%d/%d/%d value=%f n=%d "
                            "next=%d error=%d eof=%d\n",
                    j, fields, id, tag[0], tag[1], tag[2], key[0], key[1], key[2], value, n,
                    (int)fgetwc(f), ferror(f), feof(f));
            return 4;
        }
#ifdef TEST_ASCII
        // The freestanding implementation must leave the next byte untouched.
        if (key[4] != '?')
            return 16;
#endif
        if (n != (j < 40 ? 18 : 19) || fgetwc(f) != L'!' || getwc(f) != L'\n')
            return 5;
    }
    wchar_t last[2];
    int n = -1;
    if (receive(f, L" %1l[X]%n", last, &n) != 1 || n != 300 || wcscmp(last, L"X"))
        return 6;
    if (fgetwc(f) || fgetwc(f) != L'Z' || fwscanf(f, L"%d", &n) != EOF || !feof(f))
        return 7;
    if (fclose(f))
        return 8;
#ifdef TEST_ASCII
    f = tmpfile();
    errno = 0;
    if (!f || fwprintf(f, L"hi%lc!", (wint_t)0x141) >= 0 || errno != EILSEQ || !ferror(f))
        return 9;
    rewind(f);
    if (fgetwc(f) != L'h' || fgetwc(f) != L'i' || fgetwc(f) != WEOF || fclose(f))
        return 10;
#endif
    f = fopen("input.txt", "w");
    if (!f || fputs("Q 40 2.", f) < 0 || fclose(f))
        return 11;
    if (!freopen("input.txt", "r", stdin))
        return 12;
    int a, b;
    if (getwchar() != L'Q' || wscanf(L"%d", &a) != 1 || receive(NULL, L"%d", &b) != 1 ||
        getwchar() != L'.' || getwchar() != WEOF || fclose(stdin) || remove("input.txt"))
        return 13;
    if (putwchar(L'[') != L'[' || wprintf(L"%d", a + b) != 2 ||
        send(NULL, L"]%lc", (wint_t)'\n') != 2)
        return 14;
    return 0;
}
