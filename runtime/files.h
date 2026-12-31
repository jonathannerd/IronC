#ifndef IRON_FILES_H
#define IRON_FILES_H
#include <stdio.h>
void __iron_flush_streams(void);
size_t __iron_write_items(const void *, size_t, size_t, FILE *);
struct _FILE {
    int fd;
    int failed, eof;
    size_t start, end;
    int pushed, orientation;
    int writable, append, mode;
    unsigned char *buffer;
    size_t used, capacity;
    FILE *next;
    unsigned char input[4096];
};
#endif
