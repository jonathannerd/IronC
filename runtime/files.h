#ifndef IRON_FILES_H
#define IRON_FILES_H
#include <stdio.h>
struct _FILE {
    int fd;
    int failed, eof;
    int start, end;
    unsigned char input[4096];
};
#endif
