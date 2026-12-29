#include <stdlib.h>
#include <unistd.h>
#include "files.h"

static void (*handlers[32])(void);
static int count;
int atexit(void (*callback)(void)) {
    if (count == 32)
        return -1;
    handlers[count++] = callback;
    return 0;
}
void __iron_run_handlers(void) {
    while (count)
        handlers[--count]();
}
void exit(int status) {
    __iron_run_handlers();
    __iron_flush_streams();
    _exit(status);
}
void abort(void) {
    _exit(134);
}
