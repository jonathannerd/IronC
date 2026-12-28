#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>

static void (*handlers[32])(void);
static int count;
int atexit(void (*callback)(void)) {
    if (count == 32)
        return -1;
    handlers[count++] = callback;
    return 0;
}
void exit(int status) {
    while (count)
        handlers[--count]();
    fflush(NULL);
    _exit(status);
}
void abort(void) {
    _exit(134);
}
