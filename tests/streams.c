#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *last;
static void finish(void) {
    fputs("after", last);
}
int main(int argc, char **argv) {
    FILE *a = fopen("a", "wb");
    char buf[11];
    if (!a || setvbuf(a, buf, _IOFBF, sizeof buf))
        return 1;
    if (argc > 1) {
        if (fwrite("ABCDEFGH", 2, 4, a) != 4 || ftell(a) != 8)
            return 2;
        if (argv[1][0] == 'c')
            return fclose(a) == EOF ? 0 : 3;
        if (fflush(a) != EOF || !ferror(a) || ftell(a) != 8)
            return 4;
        clearerr(a);
        if (ferror(a) || fflush(a) || fclose(a))
            return 5;
        return 0;
    }
    FILE *b = fopen("b", "w");
    if (!b || setvbuf(b, NULL, _IOFBF, 4096))
        return 6;
    if (fprintf(a, "%s-%02d", "abc", 7) != 6 || ftell(a) != 6 || fputs("file", b) < 0 ||
        fflush(NULL))
        return 7;
    if (fwrite("-XYZ", 1, 4, a) != 4 || fseek(a, -2, SEEK_CUR) || ftell(a) != 8)
        return 8;
    if (fputs("12", a) < 0 || ftell(a) != 10 || fclose(a))
        return 9;
    FILE *in = fopen("a", "rb");
    char data[10];
    if (!in || fgetc(in) != 'a' || ftell(in) != 1 || fseek(in, -1, SEEK_CUR))
        return 10;
    if (fread(data, 5, 2, in) != 2 || memcmp(data, "abc-07-X12", 10) || ftell(in) != 10)
        return 11;
    if (fgetc(in) != EOF || !feof(in))
        return 12;
    rewind(in);
    if (ferror(in) || feof(in) || fgetc(in) != 'a')
        return 13;
    if (freopen("a", "rb", in) != in || getc(in) != 'a' || getc(in) != 'b' || fclose(in))
        return 18;
    for (int i = 0; i < 10000; i++)
        if (fputc(i, b) != (unsigned char)i)
            return 14;
    if (ftell(b) != 10004 || fclose(b))
        return 15;
    last = fopen("last", "w");
    if (!last || setvbuf(last, NULL, _IOFBF, 64) || atexit(finish) || fputs("before-", last) < 0)
        return 16;
    exit(0);
    return 17;
}
