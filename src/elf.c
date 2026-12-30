#include "object.h"

// All ELF structures are serialized explicitly, including padding. The
// host does not need an ELF SDK or matching structure packing.
static void reserve(Buffer *b, int count) {
    if (count < 0 || count > 120000000 - b->len)
        fail("object exceeds size limit");
    if (b->len + count <= b->capacity)
        return;
    int cap = b->capacity ? b->capacity : 128;
    while (cap < b->len + count)
        cap *= 2;
    unsigned char *data = alloc(cap);
    if (b->len)
        memcpy(data, b->data, b->len);
    b->data = data;
    b->capacity = cap;
}
void write_le(Buffer *b, unsigned long val, int width) {
    reserve(b, width);
    for (int j = 0; j < width; j++) {
        b->data[b->len++] = val;
        val >>= 8;
    }
}
void append_data(Buffer *b, void *data, int n) {
    reserve(b, n);
    if (n)
        memcpy(b->data + b->len, data, n);
    b->len += n;
}
void pad(Buffer *b, int alignment) {
    while (b->len % alignment)
        write_le(b, 0, 1);
}
static int string_at(Buffer *strings, char *s) {
    int offset = strings->len;
    append_data(strings, s, strlen(s) + 1);
    return offset;
}
// Keep section indexes stable in ordinary objects. When present, the TLS
// template and its relocations follow the seven regular ELF sections.
// Optional BSS and TBSS add no file-backed contents. Append read-only
// data and its relocation table after any zero-fill section headers.
enum {
    REL_TEXT = 3,
    REL_DATA = 4,
    SYMTAB = 5,
    STRTAB = 6,
    STACK = 7,
    TLS_SECTION = 8,
    REL_TLS = 9
};
static void symbol_entry(Buffer *b, Name *sym, int global, int bss_index, int tbss_index,
                         int ro_index) {
    write_le(b, sym->stroff, 4);
    if (sym->tls && sym->section && sym->section != TDATA && sym->section != TBSS)
        fail("TLS reference to ordinary symbol %s", sym->s);
    int binding = sym->weak ? 2 : global;
    int kind = sym->tls ? 6 : sym->section == SHN_COMMON ? 1 : 0;
    write_le(b, (binding << 4) | kind, 1);
    write_le(b, 0, 1);
    write_le(b,
             sym->section == TDATA    ? TLS_SECTION
             : sym->section == BSS    ? bss_index
             : sym->section == TBSS   ? tbss_index
             : sym->section == RODATA ? ro_index
                                      : sym->section,
             2);
    write_le(b, sym->offset, 8);
    write_le(b, sym->common_size, 8);
}
void elf_section(Buffer *b, int name, int type, int flags, int off, int size, int link, int info,
                 int align, int entsize) {
    write_le(b, name, 4);
    write_le(b, type, 4);
    write_le(b, flags, 8);
    write_le(b, 0, 8);
    write_le(b, off, 8);
    write_le(b, size, 8);
    write_le(b, link, 4);
    write_le(b, info, 4);
    write_le(b, align, 8);
    write_le(b, entsize, 8);
}
void elf_header(Buffer *b, long shoff, int sections, int strings) {
    append_data(b, "\177ELF\2\1\1", 7);
    while (b->len < 16)
        write_le(b, 0, 1);
    write_le(b, 1, 2);
    write_le(b, 62, 2);
    write_le(b, 1, 4);
    write_le(b, 0, 8);
    write_le(b, 0, 8);
    write_le(b, shoff, 8);
    write_le(b, 0, 4);
    write_le(b, 64, 2);
    write_le(b, 0, 2);
    write_le(b, 0, 2);
    write_le(b, 64, 2);
    write_le(b, sections, 2);
    write_le(b, strings, 2);
}
// Section alignment is relative to the file, including the ELF header.
static int section_start(Buffer *body, int alignment) {
    int offset = 64 + body->len;
    int aligned = align_up(offset, alignment);
    write_le(body, 0, aligned - offset);
    return aligned;
}
void write_object(Object *o, char *dest) {
    Buffer strings = {0}, symbols = {0}, textrel = {0}, datarel = {0}, body = {0}, head = {0};
    Buffer tlsrel = {0}, *tls = &o->sections[TDATA];
    Buffer rorel = {0}, *ro = &o->sections[RODATA];
    string_at(&strings, "");
    int textname = string_at(&strings, ".text"), dataname = string_at(&strings, ".data");
    int rtn = string_at(&strings, ".rela.text"), rdn = string_at(&strings, ".rela.data");
    int symname = string_at(&strings, ".symtab"), strname = string_at(&strings, ".strtab");
    int stackname = string_at(&strings, ".note.GNU-stack");
    // A label at the start of an empty TLS section still needs its own
    // section index if a .bss directive follows.
    int tn = 0, trn = 0;
    if (o->uses_tls) {
        tn = string_at(&strings, ".tdata");
        trn = string_at(&strings, ".rela.tdata");
    }
    int bss_index = o->uses_tls ? REL_TLS + 1 : STACK + 1;
    int bn = o->uses_bss ? string_at(&strings, ".bss") : 0;
    int tbss_index = bss_index + o->uses_bss;
    int tbn = o->uses_tbss ? string_at(&strings, ".tbss") : 0;
    int ro_index = tbss_index + o->uses_tbss;
    int ron = o->uses_rodata ? string_at(&strings, ".rodata") : 0;
    write_le(&symbols, 0, 24);
    int index = 1, locals = 0;
    for (int global = 0; global <= 1; global++) {
        for (Name *s = o->names; s; s = s->next) {
            if ((s->global || !s->section) != global)
                continue;
            s->index = index++;
            s->stroff = string_at(&strings, s->s);
            symbol_entry(&symbols, s, global, bss_index, tbss_index, ro_index);
        }
        if (!global)
            locals = index;
    }
    // Fixups are pushed on a stack by the encoder. Restore section
    // order so that references allocate GOT entries in first-use order.
    Fix *sorted = NULL;
    while (o->fixups) {
        Fix *r = o->fixups;
        o->fixups = r->next;
        r->next = sorted;
        sorted = r;
    }
    for (Fix *r = sorted; r; r = r->next) {
        Name *s = r->name;
        if (r->kind == PC32 && s->section == r->section && !s->global) {
            long distance = s->offset + r->addend - r->offset;
            for (int j = 0; j < 4; j++)
                o->sections[r->section].data[r->offset + j] = (unsigned long)distance >> (8 * j);
            continue;
        }
        if ((r->kind == TPOFF32) != s->tls)
            fail("incompatible TLS relocation for %s", s->s);
        Buffer *b = r->section == TEXT     ? &textrel
                    : r->section == TDATA  ? &tlsrel
                    : r->section == RODATA ? &rorel
                                           : &datarel;
        write_le(b, r->offset, 8);
        write_le(b, r->kind, 4);
        write_le(b, s->index, 4);
        write_le(b, r->addend, 8);
    }
    Buffer *text = &o->sections[TEXT], *data = &o->sections[DATA];
    int textoff = section_start(&body, o->align[TEXT]);
    append_data(&body, text->data, text->len);
    int dataoff = section_start(&body, o->align[DATA]);
    append_data(&body, data->data, data->len);
    pad(&body, 8);
    int rtoff = 64 + body.len;
    append_data(&body, textrel.data, textrel.len);
    int rdoff = 64 + body.len;
    append_data(&body, datarel.data, datarel.len);
    int symoff = 64 + body.len;
    append_data(&body, symbols.data, symbols.len);
    int rrn = rorel.len ? string_at(&strings, ".rela.rodata") : 0;
    int stroff = 64 + body.len;
    append_data(&body, strings.data, strings.len);
    pad(&body, 8);
    int toff = 0, troff = 0;
    if (o->uses_tls) {
        toff = section_start(&body, o->align[TDATA]);
        append_data(&body, tls->data, tls->len);
        pad(&body, 8);
        troff = 64 + body.len;
        append_data(&body, tlsrel.data, tlsrel.len);
    }
    int roff = 0, rroff = 0;
    if (o->uses_rodata) {
        roff = section_start(&body, o->align[RODATA]);
        append_data(&body, ro->data, ro->len);
        pad(&body, 8);
        rroff = 64 + body.len;
        append_data(&body, rorel.data, rorel.len);
    }
    int end = 64 + body.len;
    elf_header(&head, end, ro_index + o->uses_rodata + (rorel.len != 0), STRTAB);
    write_le(&body, 0, 64);
    elf_section(&body, textname, 1, 6, textoff, text->len, 0, 0, o->align[TEXT], 0);
    elf_section(&body, dataname, 1, 3, dataoff, data->len, 0, 0, o->align[DATA], 0);
    elf_section(&body, rtn, 4, 64, rtoff, textrel.len, SYMTAB, TEXT, 8, 24);
    elf_section(&body, rdn, 4, 64, rdoff, datarel.len, SYMTAB, DATA, 8, 24);
    elf_section(&body, symname, 2, 0, symoff, symbols.len, STRTAB, locals, 8, 24);
    elf_section(&body, strname, 3, 0, stroff, strings.len, 0, 0, 1, 0);
    elf_section(&body, stackname, 1, 0, stroff, 0, 0, 0, 1, 0);
    if (o->uses_tls) {
        elf_section(&body, tn, 1, 0x403, toff, tls->len, 0, 0, o->align[TDATA], 0);
        elf_section(&body, trn, 4, 64, troff, tlsrel.len, SYMTAB, TLS_SECTION, 8, 24);
    }
    if (o->uses_bss)
        elf_section(&body, bn, 8, 3, align_up(end, o->align[BSS]), o->sections[BSS].len, 0, 0,
                    o->align[BSS], 0);
    if (o->uses_tbss)
        elf_section(&body, tbn, 8, 0x403, align_up(end, o->align[TBSS]), o->sections[TBSS].len, 0,
                    0, o->align[TBSS], 0);
    if (o->uses_rodata)
        elf_section(&body, ron, 1, 2, roff, ro->len, 0, 0, o->align[RODATA], 0);
    if (rorel.len)
        elf_section(&body, rrn, 4, 64, rroff, rorel.len, SYMTAB, ro_index, 8, 24);
    FILE *f = fopen(dest, "wb");
    if (!f || fwrite(head.data, 1, head.len, f) != (size_t)head.len ||
        fwrite(body.data, 1, body.len, f) != (size_t)body.len || fclose(f))
        fail("cannot write %s", dest);
}
