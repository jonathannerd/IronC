#ifndef IRON_FILES_H
#define IRON_FILES_H
#include <stdio.h>
struct _FILE {
    int fd;
    int failed, eof;
    int start, end;
    int writable;
    char *output;
    size_t used, capacity;
    FILE *next;
    unsigned char input[4096];
};
#endif
