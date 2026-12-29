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
static void quick_one(void) {
    puts("one");
    fputs("not flushed", out);
}
static void quick_two(void) {
    puts("two");
}
static void repeated(void) {
    putchar('x');
}
int main(int argc, char **argv) {
    out = fopen("log", "wb");
    if (!out || setvbuf(out, NULL, _IOFBF, 128) || fputs("start-", out) < 0)
        return 1;
    if (argc > 1 && argv[1][0] == 'f') {
        for (int i = 0; i < 32; i++)
            if (atexit(repeated) || at_quick_exit(quick_two))
                return 3;
        if (!atexit(repeated) || !at_quick_exit(quick_two))
            return 4;
        return 46;
    }
    if (atexit(last) || atexit(first) || at_quick_exit(quick_one) || at_quick_exit(quick_two))
        return 2;
    if (argc > 1 && argv[1][0] == 'e')
        exit(43);
    if (argc > 1 && argv[1][0] == 'q')
        quick_exit(44);
    if (argc > 1 && argv[1][0] == 'i')
        _Exit(45);
    return 42;
}
