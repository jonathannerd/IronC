// SQLITE_OS_OTHER uses a test-only VFS. The database lives entirely in RAM.
// No file, dynamic extension or wall clock services are provided.
#include "sqlite3.h"
#include <stdio.h>
#include <string.h>

static int seed(sqlite3_vfs *v, int n, char *buf) {
    (void)v;
    for (int i = 0; i < n; i++)
        buf[i] = (char)(i + 1);
    return n;
}
static int no_file(sqlite3_vfs *v, sqlite3_filename name, sqlite3_file *f, int flags, int *out) {
    (void)v;
    (void)name;
    (void)flags;
    (void)out;
    f->pMethods = NULL;
    return SQLITE_CANTOPEN;
}
static sqlite3_vfs memory = {.iVersion = 1,
                             .szOsFile = sizeof(sqlite3_file),
                             .mxPathname = 256,
                             .zName = "test-only",
                             .xOpen = no_file,
                             .xRandomness = seed};
int sqlite3_os_init(void) {
    return sqlite3_vfs_register(&memory, 1);
}
int sqlite3_os_end(void) {
    return SQLITE_OK;
}

static int row(void *context, int count, char **values, char **names) {
    (void)context;
    (void)names;
    for (int i = 0; i < count; i++)
        printf("%s%s", i ? "|" : "", values[i] ? values[i] : "NULL");
    putchar('\n');
    return 0;
}
