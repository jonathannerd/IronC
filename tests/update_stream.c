#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int main(void) {
    FILE *a = tmpfile(), *b = tmpfile();
    if (!a || !b || setvbuf(a, NULL, _IOFBF, 64))
        return 1;
    if (fwrite("abcdef", 2, 3, a) != 3 || ftell(a) != 6 || fputs("other", b) < 0)
        return 2;
    rewind(a);
    // The underlying descriptor has already read to EOF. Reposition
    // relative to the next buffered byte before switching to output.
    if (fgetc(a) != 'a' || fseek(a, 0, SEEK_CUR) || ftell(a) != 1 || fwrite("XYZ", 1, 3, a) != 3 ||
        fflush(a) || fgetc(a) != 'e')
        return 3;
    rewind(a);
    rewind(b);
    char data[16];
    if (fread(data, 3, 2, a) != 2 || memcmp(data, "aXYZef", 6) || fread(data, 1, 6, b) != 5 ||
        !feof(b) || memcmp(data, "other", 5))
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
    f = fopen("record", "r");
    fpos_t pos;
    if (!f || fgetc(f) != 'a' || ungetc(EOF, f) != EOF || ungetc(255, f) != 255 || ftell(f) ||
        ungetc('q', f) != EOF || fgetpos(f, &pos))
        return 11;
    unsigned char bytes[4];
    if (fread(bytes, 2, 2, f) != 2 || bytes[0] != 255 || memcmp(bytes + 1, "bZd", 3) ||
        ftell(f) != 4 || ungetc(0, f) || fseek(f, 0, SEEK_CUR) || fgetc(f) != 'd')
        return 12;
    if (fseek(f, 0, SEEK_END) || fgetc(f) != EOF || !feof(f) || ungetc(0, f) || feof(f) ||
        ftell(f) != 5 || getc(f) || getc(f) != EOF)
        return 13;
    if (ungetc('X', f) != 'X' || fsetpos(f, &pos) || getc(f) != 'a' || fclose(f))
        return 14;
    char dir[] = "folder.XXXXXX";
    if (!mkdtemp(dir) || remove(dir) || !remove(dir) || errno != ENOENT)
        return 15;
    f = fopen("gone", "w+");
    if (!f || putc('x', f) != 'x' || remove("gone") || fseek(f, 0, SEEK_SET) || getc(f) != 'x' ||
        fclose(f))
        return 16;
    return 0;
}
