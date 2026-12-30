#include <stdio.h>
#include <string.h>

static char output[BUFSIZ];

int main(void) {
    if (setvbuf(stdout, NULL, _IOLBF, 9) || setvbuf(stderr, NULL, _IOLBF, 8))
        return 1;
    if (printf("one") != 3 || putchar('!') != '!' || puts("2") < 0 || fputs("tail", stdout) < 0)
        return 2;
    if (fprintf(stderr, "err\nmore") != 8 || fflush(NULL))
        return 3;
    if (freopen("log", "w", stdout) != stdout || setvbuf(stdout, output, _IOLBF, 7))
        return 4;
    if (fwrite("a\nb\n12345678", 3, 4, stdout) != 4 || ftell(stdout) != 12 || putchar(255) != 255 ||
        puts("x") < 0 || printf("pending") != 7 || putchar('!') != '!')
        return 5;
    if (freopen("log", "rb", stdin) != stdin || setvbuf(stdin, NULL, _IONBF, 0))
        return 6;
    // An unbuffered input request should flush pending line-buffered output.
    if (getchar() != 'a' || ftell(stdin) != 1 || fseek(stdin, -1, SEEK_END) || getchar() != '!')
        return 7;
    if (fclose(stdin) || fclose(stdout))
        return 8;
    FILE *f = fopen("log", "rb");
    char input[3], line[12];
    if (!f || setvbuf(f, input, _IOFBF, sizeof input) || !fgets(line, sizeof line, f) ||
        strcmp(line, "a\n") || getc(f) != 'b' || getc(f) != '\n')
        return 9;
    for (int i = 0; i < 8; ++i)
        if (fgetc(f) != '1' + i)
            return 10;
    if (fgetc(f) != 255 || !fgets(line, sizeof line, f) || strcmp(line, "x\n") ||
        !fgets(line, sizeof line, f) || strcmp(line, "pending!") || !feof(f) || fclose(f))
        return 11;
    f = fopen("buffer", "w");
    if (!f)
        return 12;
    setbuf(f, output);
    if (fputs("A", f) < 0 || fputc('B', f) != 'B' || fclose(f))
        return 13;
    f = fopen("buffer", "a");
    if (!f)
        return 14;
    setbuf(f, NULL);
    return fputc('C', f) != 'C' || fputc('D', f) != 'D' || fclose(f);
}
