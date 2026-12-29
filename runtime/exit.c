#include <stdlib.h>
#include <unistd.h>
#include "files.h"

typedef struct {
    void (*handlers[32])(void);
    int count;
} Callbacks;
static Callbacks normal, quick;

static int add(Callbacks *list, void (*callback)(void)) {
    if (list->count == 32)
        return -1;
    list->handlers[list->count++] = callback;
    return 0;
}
static void run(Callbacks *list) {
    // Pop before calling so a callback can register another one.
    while (list->count)
        list->handlers[--list->count]();
}
int atexit(void (*callback)(void)) {
    return add(&normal, callback);
}
int at_quick_exit(void (*callback)(void)) {
    return add(&quick, callback);
}
void __iron_run_handlers(void) {
    run(&normal);
}
void exit(int status) {
    __iron_run_handlers();
    __iron_flush_streams();
    _exit(status);
}
void _Exit(int status) {
    _exit(status);
}
void quick_exit(int status) {
    run(&quick);
    _Exit(status);
}
void abort(void) {
    _Exit(134);
}
