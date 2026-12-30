#include <errno.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    FILE *a = tmpfile(), *b = tmpfile();
    if (!a || !b || setvbuf(a, NULL, _IOFBF, 64))
        return 1;
    if (fwrite("abcdef", 2, 3, a) != 3 || ftell(a) != 6 || fputs("other", b) < 0)
        return 2;
    rewind(a);
    // The underlying descriptor has already read to EOF. Reposition
    // relative to the next buffered byte before switching to output.
    if (fgetc(a) != 'a' || fseek(a, 0, SEEK_CUR) || ftell(a) != 1 ||
        fwrite("XYZ", 1, 3, a) != 3 || fflush(a) || fgetc(a) != 'e')
        return 3;
    rewind(a);
    rewind(b);
    char data[16];
    if (fread(data, 3, 2, a) != 2 || memcmp(data, "aXYZef", 6) ||
        fread(data, 1, 6, b) != 5 || !feof(b) || memcmp(data, "other", 5))
        return 4;
    if (fclose(a) || fclose(b))
        return 5;

    FILE *f = fopen("record", "w+bx");
    if (!f || fputs("abcd", f) < 0 || fclose(f) || fopen("record", "wx"))
        return 6;
    f = fopen("record", "rb+");
    if (!f || fgetc(f) != 'a' || fseek(f, 1, SEEK_CUR) || fputc('Z', f) != 'Z' || fclose(f))
        return 7;
    f = fopen("record", "a+b");
    if (!f || setvbuf(f, data, _IOFBF, sizeof data) || fseek(f, 1, SEEK_SET) ||
        fputs("ef", f) < 0 || ftell(f) != 6)
        return 8;
    rewind(f);
    char result[8];
    if (fread(result, 1, 8, f) != 6 || memcmp(result, "abZdef", 6) || fclose(f))
        return 9;
    if (fopen("record", "w++") || errno != EINVAL || fopen("record", "rx") ||
        fopen("record", "abb") || fopen("record", ""))
        return 10;
    return 0;
}
