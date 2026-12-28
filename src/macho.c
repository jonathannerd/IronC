#include "object.h"

// Mach-O 64 relocatable object, two sections in an unnamed segment.
// The load command and relocation fields follow the platform's mach-o
// loader.h, nlist.h and x86_64/reloc.h. No host SDK structs are required.
static void u32(Buffer *b, unsigned x) {
    write_le(b, x, 4);
}
static void u64(Buffer *b, unsigned long x) {
    write_le(b, x, 8);
}
static void fixed(Buffer *b, char *s) {
    int n = strlen(s);
    append_data(b, s, n);
    write_le(b, 0, 16 - n);
}
static void section_header(Buffer *b, int istext, int addr, int size, int alignment, int off,
                           int rel, int nr) {
    fixed(b, istext ? "__text" : "__data");
    fixed(b, istext ? "__TEXT" : "__DATA");
    u64(b, addr);
    u64(b, size);
    u32(b, off);
    int power = 0;
    while ((1 << power) < alignment)
        power++;
    u32(b, power);
    u32(b, nr ? rel : 0);
    u32(b, nr);
    u32(b, istext ? 0x80000400u : 0);
    write_le(b, 0, 12);
}
static void patch(Buffer *b, int off, unsigned long bits, int width) {
    for (int j = 0; j < width; j++) {
        b->data[off + j] = bits;
        bits >>= 8;
    }
}
static void relocations(Object *o, Buffer *text, Buffer *data) {
    for (Fix *r = o->fixups; r; r = r->next) {
        Name *n = r->name;
        Buffer *target = &o->sections[r->section];
        if (r->kind == PC32 && n->section == r->section && !n->global) {
            patch(target, r->offset, n->offset + r->addend - r->offset, 4);
            continue;
        }
        int kind = r->kind == ABS64 ? 0 : r->kind == PC32 ? 1 : r->kind == PLT32 ? 2 : 3;
        int pc = kind != 0;
        int width = pc ? 4 : 8;
        patch(target, r->offset, (unsigned long)r->addend + (pc ? 4 : 0), width);
        Buffer *rel = r->section == TEXT ? text : data;
        u32(rel, r->offset);
        u32(rel, n->index | (pc << 24) | ((pc ? 2 : 3) << 25) | (1 << 27) | (kind << 28));
    }
}
void write_macho(Object *o, char *dest) {
    Buffer header = {0}, symbols = {0}, strings = {0}, textrel = {0}, datarel = {0};
    Buffer *text = &o->sections[TEXT], *data = &o->sections[DATA];
    int da = align_up(text->len, o->align[DATA]);
    int nsym = 0, counts[3] = {0};
    write_le(&strings, 0, 1);
    for (int group = 0; group < 3; group++) {
        for (Name *s = o->names; s; s = s->next) {
            int cat = !s->section ? 2 : s->global ? 1 : 0;
            if (cat != group)
                continue;
            if (!cat && s->section == TEXT && s->s[0] == 'L' && isdigit((unsigned char)s->s[1]))
                continue;
            s->index = nsym++;
            counts[cat]++;
            u32(&symbols, strings.len);
            append_data(&strings, s->s, strlen(s->s) + 1);
            write_le(&symbols, s->section ? 14 + s->global : 1, 1);
            write_le(&symbols, s->section, 1);
            write_le(&symbols, 0, 2);
            u64(&symbols, s->offset + (s->section == DATA ? da : 0));
        }
    }
    pad(&strings, 8);
    relocations(o, &textrel, &datarel);
    int start = 392, sz = da + data->len;
    int rt = align_up(start + sz, 8), rd = rt + textrel.len;
    int so = rd + datarel.len;
    u32(&header, 0xfeedfacfu);
    u32(&header, 0x01000007);
    u32(&header, 3);
    u32(&header, 1);
    u32(&header, 4);
    u32(&header, 360);
    u64(&header, 0);
    u32(&header, 25);
    u32(&header, 232);
    fixed(&header, "");
    u64(&header, 0);
    u64(&header, sz);
    u64(&header, start);
    u64(&header, sz);
    u32(&header, 7);
    u32(&header, 7);
    u32(&header, 2);
    u32(&header, 0);
    section_header(&header, 1, 0, text->len, o->align[TEXT], start, rt, textrel.len / 8);
    section_header(&header, 0, da, data->len, o->align[DATA], start + da, rd, datarel.len / 8);
    // LC_BUILD_VERSION, macOS 10.15
    u32(&header, 50);
    u32(&header, 24);
    u32(&header, 1);
    u32(&header, 0x000a0f00);
    u64(&header, 0);
    u32(&header, 2);
    u32(&header, 24);
    u32(&header, so);
    u32(&header, nsym);
    u32(&header, so + symbols.len);
    u32(&header, strings.len);
    u32(&header, 11);
    u32(&header, 80);
    int index = 0;
    for (int j = 0; j < 3; j++) {
        u32(&header, index);
        u32(&header, counts[j]);
        index += counts[j];
    }
    write_le(&header, 0, 48);
    if (header.len != start)
        fail("incorrect Mach-O header size");
    append_data(&header, text->data, text->len);
    write_le(&header, 0, da - text->len);
    append_data(&header, data->data, data->len);
    pad(&header, 8);
    append_data(&header, textrel.data, textrel.len);
    append_data(&header, datarel.data, datarel.len);
    append_data(&header, symbols.data, symbols.len);
    append_data(&header, strings.data, strings.len);
    FILE *f = fopen(dest, "wb");
    if (!f || fwrite(header.data, 1, header.len, f) != (size_t)header.len || fclose(f))
        fail("cannot write %s", dest);
}
