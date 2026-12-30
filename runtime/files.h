#ifndef IRON_FILES_H
#define IRON_FILES_H
#include <stdio.h>
void __iron_flush_streams(void);
struct _FILE {
    int fd;
    int failed, eof;
    int start, end, pushed;
    int writable, append;
    char *output;
    size_t used, capacity;
    FILE *next;
    unsigned char input[4096];
};
#endif
