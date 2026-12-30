#include <stdio.h>

// Use the current stream even when freopen changed its descriptor.
int putchar(int c) {
    return fputc(c, stdout);
}

int puts(const char *s) {
    if (fputs(s, stdout) == EOF)
        return EOF;
    return putchar('\n');
}
