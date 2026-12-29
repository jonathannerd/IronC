#include <stdio.h>
#include <stdlib.h>

static FILE *out;
static void last(void) {
    fputs("last", out);
    puts("last");
}
static void middle(void) {
    fputs("middle-", out);
    puts("middle");
}
static void first(void) {
    fputs("first-", out);
    puts("first");
    if (atexit(middle))
        abort();
}
int main(int argc, char **argv) {
    out = fopen("log", "wb");
    if (!out || setvbuf(out, NULL, _IOFBF, 128) || fputs("start-", out) < 0)
        return 1;
    if (atexit(last) || atexit(first))
        return 2;
    if (argc > 1 && argv[1][0] == 'e')
        exit(43);
    return 42;
}
