#include <wchar.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>

int main(void) {
    FILE *f = tmpfile();
    char small[7];
    if (!f || setvbuf(f, small, _IOFBF, sizeof small) || fwide(f, 0))
        return 1;
    if (fputwc(L'A', f) != L'A' || fwide(f, 0) <= 0 || fwide(f, -1) <= 0)
        return 2;
    if (putwc(0, f) || fputws(L"bravo\nend", f) < 0 || fflush(f))
        return 3;
    rewind(f);
    if (fwide(f, 0) <= 0 || getwc(f) != L'A' || fgetwc(f) != 0)
        return 4;
    fpos_t save;
    if (fgetpos(f, &save) || fgetwc(f) != L'b' || ungetwc(L'B', f) != L'B')
        return 5;
    wchar_t buf[12];
    if (fgetws(buf, 4, f) != buf || wcscmp(buf, L"Bra"))
        return 6;
    if (fsetpos(f, &save) || fgetws(buf, 12, f) != buf || wcscmp(buf, L"bravo\n"))
        return 7;
    if (!fgetws(buf, 12, f) || wcscmp(buf, L"end") || !feof(f) || ferror(f))
        return 8;
    if (fgetwc(f) != WEOF || ungetwc(WEOF, f) != WEOF || ungetwc(L'!', f) != L'!' || feof(f) ||
        getwc(f) != L'!' || getwc(f) != WEOF)
        return 9;
    if (fclose(f))
        return 10;
    f = fopen("wide.txt", "w+");
    if (!f || fwide(f, 1) <= 0 || fputws(L"line\n", f) < 0)
        return 11;
    if (!freopen("wide.txt", "r", f) || fwide(f, 0) || fgetc(f) != 'l' || fwide(f, 1) >= 0)
        return 12;
    if (fclose(f) || remove("wide.txt"))
        return 13;
#ifdef TEST_ASCII
    f = tmpfile();
    if (!f || fwide(f, 1) <= 0)
        return 14;
    errno = 0;
    if (fputwc(0x141, f) != WEOF || errno != EILSEQ || !ferror(f))
        return 15;
    clearerr(f);
    if (ferror(f) || fputwc(L'!', f) != L'!' || ftell(f) != 1 || fclose(f))
        return 16;
    f = fopen("bad.txt", "w");
    if (!f || fputc(255, f) == EOF || fputc('!', f) == EOF || fclose(f))
        return 17;
    f = fopen("bad.txt", "r");
    errno = 0;
    if (!f || fgetwc(f) != WEOF || errno != EILSEQ || !ferror(f) || feof(f))
        return 18;
    clearerr(f);
    if (fgetwc(f) != L'!' || ungetwc(0, f) || ftell(f) != 1 || getwc(f) != 0 || fclose(f) ||
        remove("bad.txt"))
        return 19;
#endif
    return 0;
}
