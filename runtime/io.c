#include <stdio.h>
#include <string.h>

// Negative kernel results are reported as EOF. No thread-local errno yet.
long write(int fd, const void *buf, size_t count);

static int write_all(const char *bytes, size_t count) {
    while (count) {
        long n = write(1, bytes, count);
        if (n <= 0)
            return EOF;
        bytes += n;
        count -= (size_t)n;
    }
    return 0;
}

int putchar(int c) {
    char byte = (unsigned char)c;
    return write_all(&byte, 1) == EOF ? EOF : (unsigned char)byte;
}

int puts(const char *s) {
    if (write_all(s, strlen(s)) == EOF)
        return EOF;
    return putchar('\n');
}
