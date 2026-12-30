#ifndef OBJECT_H
#define OBJECT_H
#include "iron.h"

typedef struct Buffer Buffer;
typedef struct Name Name;
typedef struct Fix Fix;
typedef struct Object Object;
struct Buffer {
    unsigned char *data;
    int len, capacity;
};
struct Name {
    char *s;
    int section, offset, global, index, stroff, tls, weak, referenced;
    int common_size;
    Name *next, *hash_next;
};
struct Fix {
    int section, offset, kind, short_opcode;
    long addend;
    Name *name;
    Fix *next;
};
struct Object {
    Buffer sections[7];
    int section, align[7], uses_tls, uses_bss, uses_tbss, uses_rodata;
    Name *names, *bucket[1024];
    Fix *fixups;
};
enum {
    TEXT = 1,
    DATA = 2,
    TDATA = 3,
    BSS = 4,
    TBSS = 5,
    RODATA = 6,
    SHN_COMMON = 0xfff2,
    ABS64 = 1,
    PC32 = 2,
    PLT32 = 4,
    GOTPCREL = 9,
    TPOFF32 = 23
};
void write_le(Buffer *b, unsigned long val, int width);
void pad(Buffer *b, int alignment);
void append_data(Buffer *b, void *data, int n);
void write_macho(Object *o, char *dest);
void elf_header(Buffer *b, long shoff, int sections, int strings);
void elf_section(Buffer *b, int name, int type, int flags, int off, int size, int link, int info,
                 int align, int entsize);
void write_object(Object *o, char *dest);
#endif
