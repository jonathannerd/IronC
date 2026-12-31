#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#include "object.h"
#include <unistd.h>
#include <sys/stat.h>

// A small static linker for x86-64 ET_REL. Addresses below are file
// offsets until symbol resolution. Both PT_LOADs use the same bias.
enum { BASE = 0x400000, PAGE = 4096, PROGBITS = 1, SYMS = 2, STRINGS = 3, RELA = 4, NOBITS = 8 };
typedef struct Input Input;
typedef struct Section Section;
typedef struct Entry Entry;
struct Section {
    char *name;
    int output, entsize;
    int kind, flags, align, link, info, zero_fill;
    long start, size, offset;
};
struct Input {
    char *path;
    unsigned char *bytes;
    long size;
    int count, nsyms, ar_offset;
    Section *sections, *symtab, *strings;
    long *got;
    int *indices;
    Input *next;
};
struct Entry {
    char *name;
    long addr, got, symbol;
    Input *file;
    int index, weak, needed, tls, common_align, common_size;
    Entry *next;
};
static Entry *defined[1024];
static Buffer image;
static int memory_end;
static int tls_start, tls_filesz, tls_size, tls_align;
static char *pending;
static void cleanup(void) {
    if (pending)
        unlink(pending);
}
static void bounds(Input *f, long offset, long size) {
    if (offset < 0 || size < 0 || size > f->size || offset > f->size - size)
        fail("%s: invalid ELF range", f->path);
}
static unsigned long get(Input *f, long offset, int width) {
    bounds(f, offset, width);
    unsigned long v = 0;
    for (int i = width - 1; i >= 0; i--)
        v = (v << 8) | f->bytes[offset + i];
    return v;
}
static void check_index(Input *f, int j) {
    if (j <= 0 || j >= f->count)
        fail("%s: bad section index", f->path);
}
static Input *read_input(char *path) {
    Input *f = alloc(sizeof(Input));
    f->path = path;
    FILE *in = fopen(path, "rb");
    if (!in || fseek(in, 0, SEEK_END))
        fail("cannot open %s", path);
    f->size = ftell(in);
    if (f->size < 64 || f->size > 100000000)
        fail("%s: invalid object size", path);
    rewind(in);
    f->bytes = alloc(f->size + 1);
    if (fread(f->bytes, 1, f->size, in) != (size_t)f->size || fclose(in))
        fail("cannot read %s", path);
    return f;
}
static void parse_object(Input *f) {
    char *path = f->path;
    if (memcmp(f->bytes, "\177ELF\2\1\1", 7) || get(f, 16, 2) != 1 || get(f, 18, 2) != 62 ||
        get(f, 58, 2) != 64)
        fail("%s: expected x86-64 ELF relocatable", path);
    long sh = get(f, 40, 8);
    f->count = get(f, 60, 2);
    bounds(f, sh, 64 * f->count);
    f->sections = alloc(f->count * sizeof(Section));
    for (int j = 1; j < f->count; j++) {
        long p = sh + j * 64;
        Section *s = &f->sections[j];
        s->kind = get(f, p + 4, 4);
        s->flags = get(f, p + 8, 8);
        s->start = get(f, p + 24, 8);
        s->size = get(f, p + 32, 8);
        s->link = get(f, p + 40, 4);
        s->info = get(f, p + 44, 4);
        s->align = get(f, p + 48, 8);
        if (s->size < 0 || s->size > 100000000)
            fail("%s: section too large", path);
        if (s->kind != NOBITS)
            bounds(f, s->start, s->size);
        else if ((s->flags & 3) == 3)
            s->zero_fill = 1;
        if (s->kind == SYMS) {
            if (f->symtab || s->size % 24 || get(f, p + 56, 8) != 24)
                fail("%s: invalid symbol table", path);
            f->symtab = s;
            check_index(f, s->link);
            f->strings = &f->sections[s->link];
            f->nsyms = s->size / 24;
            f->got = alloc(f->nsyms * sizeof(long));
        }
        if (s->kind == RELA && (s->size % 24 || get(f, p + 56, 8) != 24))
            fail("%s: bad relocation table", path);
        if ((s->flags & 2) && (s->kind != PROGBITS && s->kind != NOBITS))
            fail("%s: unsupported allocated section %d", path, s->kind);
        if ((s->flags & 2) && (s->flags & 5) == 5)
            fail("%s: writable code unsupported", path);
        if ((s->flags & 1024) && (s->flags & 7) != 3)
            fail("%s: invalid TLS section flags", path);
        if (s->kind == 9)
            fail("%s: expected explicit relocation addends", path);
    }
    // A relocation writing into NOBITS requires actual file bytes.
    for (int j = 1; j < f->count; j++) {
        Section *r = &f->sections[j];
        if (r->kind == RELA && r->size) {
            check_index(f, r->info);
            f->sections[r->info].zero_fill = 0;
        }
    }
    if (!f->symtab || f->strings->kind != STRINGS || !f->strings->size ||
        get(f, f->strings->start + f->strings->size - 1, 1))
        fail("%s: invalid string table", path);
}
enum { EXECUTABLE, READ_ONLY, WRITABLE, TLS_INIT, ZERO_DATA, TLS_ZERO };
static int layout_group(Section *s) {
    if (s->flags & 1024)
        return s->zero_fill ? TLS_ZERO : TLS_INIT;
    if (s->zero_fill)
        return ZERO_DATA;
    if (s->flags & 4)
        return EXECUTABLE;
    return (s->flags & 1) ? WRITABLE : READ_ONLY;
}
static int layout(Input *inputs, int group, int end) {
    for (Input *f = inputs; f; f = f->next) {
        for (int j = 1; j < f->count; j++) {
            Section *s = &f->sections[j];
            if (!(s->flags & 2) || layout_group(s) != group)
                continue;
            if (!s->align)
                s->align = 1;
            if (s->align < 1 || s->align > PAGE || (s->align & (s->align - 1)))
                fail("%s: invalid alignment", f->path);
            if (s->zero_fill) {
                s->offset = align_up(end, s->align);
                if (s->size > 120000000 - s->offset)
                    fail("%s: zero-filled image exceeds size limit", f->path);
                end = s->offset + s->size;
                continue;
            }
            if (s->flags & 4) {
                while (image.len % s->align)
                    write_le(&image, 204, 1);
            } else
                pad(&image, s->align);
            s->offset = image.len;
            if (s->kind == NOBITS)
                write_le(&image, 0, s->size);
            else
                append_data(&image, f->bytes + s->start, s->size);
        }
    }
    return end;
}
// Only initialized bytes belong to the file template. The per-thread
// mapping extends it with zeroes. TPOFF is relative to its aligned end.
static void layout_tls(Input *files) {
    for (Input *f = files; f; f = f->next)
        for (int j = 1; j < f->count; j++) {
            Section *s = &f->sections[j];
            if (!(s->flags & 1024))
                continue;
            if (s->align < 0 || s->align > PAGE || (s->align & (s->align - 1)))
                fail("%s: invalid TLS alignment", f->path);
            if (tls_align < 16)
                tls_align = 16;
            if (s->align > tls_align)
                tls_align = s->align;
        }
    if (!tls_align)
        return;
    pad(&image, tls_align);
    tls_start = image.len;
    layout(files, TLS_INIT, 0);
    tls_filesz = image.len - tls_start;
    // These addresses are used only for TLS-relative displacements. The
    // next ordinary section can start immediately after the file bytes.
    int end = layout(files, TLS_ZERO, image.len);
    tls_size = align_up(end - tls_start, tls_align);
}
static char *symbol_name(Input *f, long pos) {
    long n = get(f, pos, 4);
    if (n >= f->strings->size)
        fail("%s: invalid symbol name", f->path);
    return (char *)f->bytes + f->strings->start + n;
}
static Entry *lookup(char *name, int create) {
    unsigned hash = 0;
    for (char *p = name; *p; p++)
        hash = hash * 31 + *p;
    hash %= 1024;
    for (Entry *e = defined[hash]; e; e = e->next)
        if (!strcmp(e->name, name))
            return e;
    if (!create)
        return NULL;
    Entry *e = alloc(sizeof(Entry));
    e->name = name;
    e->next = defined[hash];
    defined[hash] = e;
    return e;
}
static long address(Input *f, long pos, int j) {
    long value = get(f, pos + 8, 8);
    if (j == 0xfff1)
        return value;
    check_index(f, j);
    Section *s = &f->sections[j];
    if (!s->offset || value < 0 || value > s->size)
        fail("%s: invalid allocated symbol", f->path);
    return BASE + s->offset + value;
}
static void collect(Input *f) {
    for (int j = 1; j < f->nsyms; j++) {
        long p = f->symtab->start + j * 24;
        int sec = get(f, p + 6, 2), binding = get(f, p + 4, 1) >> 4;
        if (!sec || (!binding && sec != SHN_COMMON))
            continue;
        char *name = symbol_name(f, p);
        if (binding > 2)
            fail("%s: unsupported symbol %s", f->path, name);
        Entry *e = lookup(name, 1);
        // A regular definition wins over common storage. Common wins over
        // weak definitions and merges size and alignment independently.
        if (sec == SHN_COMMON) {
            unsigned long align = get(f, p + 8, 8), size = get(f, p + 16, 8);
            int kind = get(f, p + 4, 1) & 15;
            if (binding != 1 || (kind != 1 && kind != 5) || !align || align > PAGE ||
                (align & (align - 1)) || size > 100000000)
                fail("%s: invalid common symbol %s", f->path, name);
            if (e->file && !e->weak && !e->common_align)
                continue;
            if (align > (unsigned long)e->common_align)
                e->common_align = align;
            if (size > (unsigned long)e->common_size)
                e->common_size = size;
            e->file = f;
            e->symbol = p;
            e->tls = e->weak = 0;
            continue;
        }
        if (e->file && binding == 2)
            continue;
        if (e->file && !e->weak && !e->common_align)
            fail("%s: duplicate definition of %s", f->path, name);
        e->common_align = 0;
        // GOT space must be reserved before BSS addresses are final.
        if (sec != 0xfff1)
            check_index(f, sec);
        e->file = f;
        e->symbol = p;
        e->tls = sec != 0xfff1 && (f->sections[sec].flags & 1024) != 0;
        e->weak = binding == 2;
    }
}
static void bind_addresses(void) {
    for (int j = 0; j < 1024; j++)
        for (Entry *e = defined[j]; e; e = e->next) {
            if (e->common_align) {
                int at = align_up(memory_end, e->common_align);
                if (e->common_size > 120000000 - at)
                    fail("common storage exceeds size limit at %s", e->name);
                e->addr = BASE + at;
                memory_end = at + e->common_size;
            } else {
                int section = get(e->file, e->symbol + 6, 2);
                e->addr = address(e->file, e->symbol, section);
            }
        }
}
static long resolve(Input *f, unsigned long index) {
    if (index >= (unsigned long)f->nsyms)
        fail("%s: bad symbol index", f->path);
    long p = f->symtab->start + index * 24;
    int sec = get(f, p + 6, 2), binding = get(f, p + 4, 1) >> 4;
    if (!binding && sec)
        return address(f, p, sec);
    char *name = symbol_name(f, p);
    Entry *e = lookup(name, 0);
    if (e)
        return e->addr;
    if (binding == 2)
        return 0;
    fail("%s: undefined symbol %s", f->path, name);
    return 0;
}
// Give each referenced global one GOT slot in definition order, even
// when several translation units contain independent undefined entries.
static Entry *global_entry(Input *f, unsigned long index) {
    if (index >= (unsigned long)f->nsyms)
        fail("%s: bad symbol index", f->path);
    long p = f->symtab->start + 24 * index;
    if (!(get(f, p + 4, 1) >> 4))
        return NULL;
    return lookup(symbol_name(f, p), 0);
}
static long reserve_got(void) {
    pad(&image, 8);
    long addr = BASE + image.len;
    write_le(&image, 0, 8);
    return addr;
}
static void prepare_got(Input *files) {
    for (Input *f = files; f; f = f->next) {
        for (int j = 1; j < f->count; j++) {
            Section *r = &f->sections[j];
            if (r->kind != RELA)
                continue;
            for (long p = r->start; p < r->start + r->size; p += 24) {
                int type = get(f, p + 8, 4);
                if (type != GOTPCREL && type != 41 && type != 42)
                    continue;
                unsigned long index = get(f, p + 12, 4);
                Entry *e = global_entry(f, index);
                if (e)
                    e->needed = 1;
                else if (!f->got[index])
                    f->got[index] = reserve_got();
            }
        }
    }
    for (Input *f = files; f; f = f->next) {
        for (int j = 1; j < f->nsyms; j++) {
            if (!get(f, f->symtab->start + 24 * j + 6, 2))
                continue;
            Entry *e = global_entry(f, j);
            if (e && e->needed && !e->got)
                e->got = reserve_got();
        }
    }
}
static void relocate(Input *f) {
    for (int j = 1; j < f->count; j++) {
        Section *r = &f->sections[j];
        if (r->kind != RELA)
            continue;
        check_index(f, r->info);
        check_index(f, r->link);
        if (&f->sections[r->link] != f->symtab)
            fail("%s: bad relocation symbol table", f->path);
        Section *target = &f->sections[r->info];
        if (!target->offset)
            continue;
        for (long p = r->start; p < r->start + r->size; p += 24) {
            long offset = get(f, p, 8);
            int type = get(f, p + 8, 4);
            unsigned long index = get(f, p + 12, 4), addend = get(f, p + 16, 8);
            if (!type)
                continue;
            int width = type == ABS64 ? 8 : 4;
            if (offset < 0 || offset > target->size - width)
                fail("%s: relocation outside section", f->path);
            long at = target->offset + offset;
            unsigned long value = resolve(f, index);
            Entry *global = global_entry(f, index);
            int section = get(f, f->symtab->start + index * 24 + 6, 2);
            int tls =
                global ? global->tls
                       : section > 0 && section < f->count && (f->sections[section].flags & 1024);
            if ((type == TPOFF32) != tls)
                fail("%s: incompatible TLS relocation", f->path);
            if (type == TPOFF32) {
                if (!tls_size)
                    fail("%s: empty TLS template", f->path);
                value -= BASE + tls_start + tls_size;
            }
            if (type == GOTPCREL || type == 41 || type == 42) {
                long slot = global ? global->got : f->got[index];
                if (slot < BASE || slot - BASE > image.len - 8)
                    fail("%s: invalid GOT slot", f->path);
                for (int k = 0; k < 8; k++)
                    image.data[slot - BASE + k] = value >> (8 * k);
                value = slot;
                type = PC32;
            }
            value += addend;
            if (type == PC32 || type == PLT32)
                value -= BASE + at;
            else if (type != ABS64 && type != 10 && type != 11 && type != TPOFF32)
                fail("%s: unsupported relocation %d", f->path, type);
            if (width == 4 && (type == 10 ? value > 4294967295UL : (long)value != (int)value))
                fail("%s: relocation overflow", f->path);
            for (int k = 0; k < width; k++) {
                image.data[at + k] = value;
                value >>= 8;
            }
        }
    }
}
static void segment(Buffer *h, int kind, int flags, int start, int size, int memory) {
    write_le(h, kind, 4);
    write_le(h, flags, 4);
    write_le(h, start, 8);
    write_le(h, kind == 1 || kind == 7 ? BASE + start : 0, 8);
    write_le(h, kind == 1 || kind == 7 ? BASE + start : 0, 8);
    write_le(h, size, 8);
    write_le(h, memory, 8);
    write_le(h, kind == 1 ? PAGE : kind == 7 ? tls_align : 16, 8);
}
typedef struct Demand Demand;
struct Demand {
    char *name;
    int supplied, needed;
    Demand *next;
};
static Demand *requests[1024];
static Demand *demand(char *name) {
    unsigned h = 0;
    for (char *p = name; *p; p++)
        h = h * 31 + *p;
    h %= 1024;
    for (Demand *d = requests[h]; d; d = d->next)
        if (!strcmp(name, d->name))
            return d;
    Demand *d = alloc(sizeof(Demand));
    d->name = name;
    d->next = requests[h];
    requests[h] = d;
    return d;
}
static int scan_symbols(Input *f, int add) {
    for (int j = 1; j < f->nsyms; j++) {
        long pos = f->symtab->start + 24 * j;
        int binding = get(f, pos + 4, 1) >> 4;
        if (!binding)
            continue;
        int defined_here = get(f, pos + 6, 2) != 0;
        Demand *d = demand(symbol_name(f, pos));
        if (add) {
            if (defined_here)
                d->supplied = 1;
            else if (binding != 2)
                d->needed = 1;
        } else if (defined_here && d->needed && !d->supplied)
            return 1;
    }
    return 0;
}
static Input **select_inputs(Input **tail, Input *file) {
    if (memcmp(file->bytes, "!<arch>\n", 8)) {
        parse_object(file);
        scan_symbols(file, 1);
        *tail = file;
        return &file->next;
    }
    Input *members = NULL, **end = &members;
    for (long off = 8; off < file->size;) {
        bounds(file, off, 60);
        char *h = (char *)file->bytes + off;
        if (h[58] != '`' || h[59] != '\n')
            fail("%s: invalid archive header", file->path);
        long size = strtol(slice(h + 48, 10), NULL, 10);
        long start = off + 60;
        bounds(file, start, size);
        off = start + size + (size & 1);
        if (!memcmp(h, "/ ", 2) || !memcmp(h, "//", 2) || !memcmp(h, "/SYM64/", 7))
            continue;
        char *name = slice(h, 16);
        if (!strncmp(h, "#1/", 3)) {
            long n = strtol(slice(h + 3, 13), NULL, 10);
            if (n < 1 || n > size)
                fail("%s: invalid member name", file->path);
            name = slice((char *)file->bytes + start, n);
            start += n;
            size -= n;
        }
        if (!strncmp(name, "__.SYMDEF", 9))
            continue;
        char *space = strchr(name, ' ');
        if (space)
            *space = 0;
        Input *member = alloc(sizeof(Input));
        member->bytes = file->bytes + start;
        member->size = size;
        member->path = fmt("%s(%s)", file->path, name);
        if (size < 64)
            fail("%s: truncated archive member", member->path);
        parse_object(member);
        *end = member;
        end = &member->next;
    }
    // Traditional left-to-right archives. Rescan until the selected
    // members have introduced no further resolvable dependencies.
    int changed = 1;
    while (changed) {
        changed = 0;
        Input **cursor = &members;
        while (*cursor) {
            Input *f = *cursor;
            if (!scan_symbols(f, 0)) {
                cursor = &f->next;
                continue;
            }
            *cursor = f->next;
            scan_symbols(f, 1);
            f->next = NULL;
            *tail = f;
            tail = &f->next;
            changed = 1;
        }
    }
    return tail;
}
static void big_endian(Buffer *b, unsigned value) {
    for (int j = 3; j >= 0; j--)
        write_le(b, value >> (8 * j), 1);
}
static void member_header(Buffer *b, char *name, long size) {
    char *h = fmt("%-16s%-12d%-6d%-6d%-8s%-10ld`\n", name, 0, 0, 0, "100644", size);
    if (strlen(h) != 60)
        fail("invalid archive member header");
    append_data(b, h, 60);
}
static void save_buffer(char *path, Buffer *buf, int executable_mode) {
    char *tmp = fmt("%s.XXXXXX", path);
    int fd = mkstemp(tmp);
    if (fd < 0)
        fail("cannot create output");
    pending = tmp;
    atexit(cleanup);
    FILE *out = fdopen(fd, "wb");
    if (!out || fwrite(buf->data, 1, buf->len, out) != (size_t)buf->len || fclose(out))
        fail("failed to write output");
    if ((executable_mode && chmod(tmp, 0755)) || rename(tmp, path))
        fail("cannot install %s", path);
    pending = NULL;
}
// A partial link preserves the input sections separately. Symbol values,
// relocation offsets and addends therefore remain section-relative. Only
// indexes and string offsets need translating. Do not allocate COMMON or
// a GOT until the final link has seen every definition.
static int add_string(Buffer *strings, char *s) {
    int n = strings->len;
    append_data(strings, s, strlen(s) + 1);
    return n;
}
static void map_sections(Input *f, int *count) {
    int names = get(f, 62, 2);
    check_index(f, names);
    Section *str = &f->sections[names];
    if (str->kind != STRINGS || !str->size || get(f, str->start + str->size - 1, 1))
        fail("%s: invalid section names", f->path);
    long sh = get(f, 40, 8);
    for (int j = 1; j < f->count; j++) {
        Section *s = &f->sections[j];
        if (s == f->symtab || s == f->strings || j == names)
            continue;
        long p = sh + j * 64;
        unsigned long name = get(f, p, 4), align = get(f, p + 48, 8), entsize = get(f, p + 56, 8);
        if (name >= (unsigned long)str->size || align > PAGE || (align & (align - 1)) ||
            entsize > 100000000)
            fail("%s: invalid section metadata", f->path);
        s->name = (char *)f->bytes + str->start + name;
        s->entsize = entsize;
        // Clang's excluded address-significance table contains old
        // symbol indexes. Omitting the hint conservatively makes every
        // address significant, including in a mixed input without hints.
        if (s->kind == 0x6fff4c03 && get(f, p + 8, 8) == 0x80000000UL &&
            !strcmp(s->name, ".llvm_addrsig"))
            continue;
        // Only RELA has index-bearing fields in the supported subset.
        if (s->kind == RELA) {
            check_index(f, s->link);
            check_index(f, s->info);
            if (&f->sections[s->link] != f->symtab || (s->flags & ~64))
                fail("%s: invalid relocation metadata", f->path);
        } else if ((s->kind != PROGBITS && s->kind != NOBITS) || s->link || s->info ||
                   (get(f, p + 8, 8) & ~(1024UL | 32UL | 16UL | 7UL))) {
            fail("%s: unsupported section for -r: %s", f->path, s->name);
        }
        if (*count >= 0xff00 - 1)
            fail("too many sections for -r");
        s->output = (*count)++;
    }
    f->indices = alloc(f->nsyms * sizeof(int));
}
// After collect has selected definitions, choose one representative for
// each remaining undefined global, preferring a strong reference.
static void partial_references(Input *f) {
    for (int j = 1; j < f->nsyms; j++) {
        long p = f->symtab->start + 24 * j;
        int info = get(f, p + 4, 1), binding = info >> 4, sec = get(f, p + 6, 2);
        if (binding > 2 || (info & 15) > 6 || get(f, p + 5, 1))
            fail("%s: unsupported symbol attributes for -r", f->path);
        if (sec && sec != 0xfff1 && sec != SHN_COMMON) {
            check_index(f, sec);
            Section *s = &f->sections[sec];
            if (!s->output || s->kind == RELA || get(f, p + 8, 8) > (unsigned long)s->size)
                fail("%s: invalid symbol section", f->path);
        }
        if (sec)
            continue;
        if (!binding)
            fail("%s: undefined local symbol", f->path);
        Entry *e = lookup(symbol_name(f, p), 1);
        if (!e->file || (!get(e->file, e->symbol + 6, 2) && e->weak && binding == 1)) {
            e->file = f;
            e->symbol = p;
            e->weak = binding == 2;
        }
    }
}
static void partial_symbols(Input *f, int pass, Buffer *symbols, Buffer *strings) {
    for (int j = 1; j < f->nsyms; j++) {
        long p = f->symtab->start + 24 * j;
        int binding = get(f, p + 4, 1) >> 4;
        // Preserve first-definition order for GOT allocation, even if a
        // previous input referenced the same name before its definition.
        int group = !binding ? 0 : get(f, p + 6, 2) ? 1 : 2;
        if (group != pass)
            continue;
        char *name = symbol_name(f, p);
        Entry *e = binding ? lookup(name, 0) : NULL;
        if (e && e->index) {
            f->indices[j] = e->index;
            continue;
        }
        int index = symbols->len / 24;
        f->indices[j] = index;
        Input *owner = f;
        if (e) {
            e->index = index;
            owner = e->file;
            p = e->symbol;
        }
        int sec = get(owner, p + 6, 2);
        if (sec && sec != 0xfff1 && sec != SHN_COMMON)
            sec = owner->sections[sec].output;
        write_le(symbols, *name ? add_string(strings, name) : 0, 4);
        write_le(symbols, get(owner, p + 4, 2), 2);
        write_le(symbols, sec, 2);
        if (sec == SHN_COMMON) {
            write_le(symbols, e->common_align, 8);
            write_le(symbols, e->common_size, 8);
        } else
            append_data(symbols, owner->bytes + p + 8, 16);
    }
}
static void partial_section(Input *f, Section *s, Buffer *out, Buffer *headers, Buffer *strings) {
    int a = s->align ? s->align : 1;
    int offset = align_up(out->len, a);
    int link = 0, info = 0;
    if (s->kind != NOBITS)
        pad(out, a);
    if (s->kind == RELA) {
        Section *target = &f->sections[s->info];
        link = 1;
        info = target->output;
        if (!info || target->kind == RELA)
            fail("%s: invalid partial link relocation target", f->path);
        for (long p = s->start; p < s->start + s->size; p += 24) {
            unsigned long sym = get(f, p + 12, 4);
            if (sym >= (unsigned long)f->nsyms || get(f, p, 8) > (unsigned long)target->size)
                fail("%s: invalid partial link relocation", f->path);
            append_data(out, f->bytes + p, 12);
            write_le(out, f->indices[sym], 4);
            append_data(out, f->bytes + p + 16, 8);
        }
    } else if (s->kind != NOBITS)
        append_data(out, f->bytes + s->start, s->size);
    elf_section(headers, add_string(strings, s->name), s->kind, s->flags, offset, s->size, link,
                info, a, s->entsize);
}
static void relocatable(Input *files, char *path) {
    Buffer out = {0}, strings = {0}, symbols = {0}, headers = {0}, head = {0};
    // Reserve 0 for the null section, 1 for symbols, 2 for both kinds of strings.
    int count = 3;
    for (Input *f = files; f; f = f->next) {
        map_sections(f, &count);
        collect(f);
    }
    for (Input *f = files; f; f = f->next)
        partial_references(f);
    write_le(&strings, 0, 1);
    write_le(&symbols, 0, 24);
    for (Input *f = files; f; f = f->next)
        partial_symbols(f, 0, &symbols, &strings);
    int first_global = symbols.len / 24;
    for (int pass = 1; pass <= 2; pass++)
        for (Input *f = files; f; f = f->next)
            partial_symbols(f, pass, &symbols, &strings);
    write_le(&out, 0, 64);
    for (Input *f = files; f; f = f->next)
        for (int j = 1; j < f->count; j++)
            if (f->sections[j].output)
                partial_section(f, &f->sections[j], &out, &headers, &strings);
    int symname = add_string(&strings, ".symtab");
    int strname = add_string(&strings, ".strtab");
    pad(&out, 8);
    int symoff = out.len;
    append_data(&out, symbols.data, symbols.len);
    int stroff = out.len;
    append_data(&out, strings.data, strings.len);
    pad(&out, 8);
    elf_header(&head, out.len, count, 2);
    memcpy(out.data, head.data, 64);
    write_le(&out, 0, 64);
    elf_section(&out, symname, SYMS, 0, symoff, symbols.len, 2, first_global, 8, 24);
    elf_section(&out, strname, STRINGS, 0, stroff, strings.len, 0, 0, 1, 0);
    append_data(&out, headers.data, headers.len);
    save_buffer(path, &out, 0);
}
static void archive(Input *inputs, char *path) {
    Buffer names = {0}, members = {0}, index = {0};
    int count = 0;
    for (Input *f = inputs; f; f = f->next) {
        f->ar_offset = members.len;
        char *base = strrchr(f->path, '/');
        base = base ? base + 1 : f->path;
        if (strlen(base) > 15 || strchr(base, ' '))
            fail("archive writer requires simple names up to 15 bytes");
        member_header(&members, fmt("%s/", base), f->size);
        append_data(&members, f->bytes, f->size);
        if (f->size & 1)
            write_le(&members, 10, 1);
        for (int j = 1; j < f->nsyms; j++) {
            long p = f->symtab->start + 24 * j;
            if (!(get(f, p + 4, 1) >> 4) || !get(f, p + 6, 2))
                continue;
            char *name = symbol_name(f, p);
            append_data(&names, name, strlen(name) + 1);
            count++;
        }
    }
    int size = 4 + 4 * count + names.len;
    append_data(&index, "!<arch>\n", 8);
    member_header(&index, "/", size);
    big_endian(&index, count);
    for (Input *f = inputs; f; f = f->next) {
        for (int j = 1; j < f->nsyms; j++) {
            long p = f->symtab->start + 24 * j;
            if ((get(f, p + 4, 1) >> 4) && get(f, p + 6, 2))
                big_endian(&index, 68 + size + (size & 1) + f->ar_offset);
        }
    }
    append_data(&index, names.data, names.len);
    if (size & 1)
        write_le(&index, 10, 1);
    append_data(&index, members.data, members.len);
    save_buffer(path, &index, 0);
}
static void executable(long entry, int text_end, int rodata, int data, char *path) {
    if (entry < BASE + PAGE || entry >= BASE + text_end)
        fail("entry outside executable segment");
    Buffer h = {0};
    append_data(&h, "\177ELF\2\1\1", 7);
    write_le(&h, 0, 9);
    write_le(&h, 2, 2);
    write_le(&h, 62, 2);
    write_le(&h, 1, 4);
    write_le(&h, entry, 8);
    write_le(&h, 64, 8);
    write_le(&h, 0, 12);
    write_le(&h, 64, 2);
    write_le(&h, 56, 2);
    write_le(&h, 4 + (tls_size != 0) + (rodata < data), 2);
    write_le(&h, 0, 6);
    // Keep the program header table readable for startup's auxiliary
    // vector walk. Only pages containing instructions are executable.
    segment(&h, 1, 4, 0, PAGE, PAGE);
    segment(&h, 1, 5, PAGE, rodata - PAGE, rodata - PAGE);
    if (rodata < data)
        segment(&h, 1, 4, rodata, data - rodata, data - rodata);
    segment(&h, 1, 6, data, image.len - data, memory_end - data);
    if (tls_size)
        segment(&h, 7, 4, tls_start, tls_filesz, tls_size);
    segment(&h, 0x6474e551, 6, 0, 0, 0);
    memcpy(image.data, h.data, h.len);
    save_buffer(path, &image, 1);
}
int main(int argc, char **argv) {
    atexit(release_arena);
    Input *files = NULL, **tail = &files;
    char *output = "a.out", *entry = "_start";
    int make_archive = 0, partial = 0, explicit_entry = 0;
    char *paths[1024];
    int count = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-r")) {
            partial = 1;
            continue;
        }
        if (!strcmp(argv[i], "--archive")) {
            make_archive = 1;
            continue;
        }
        if (!strcmp(argv[i], "-static"))
            continue;
        if (!strcmp(argv[i], "-m") && i + 1 < argc && !strcmp(argv[i + 1], "elf_x86_64")) {
            i++;
            continue;
        }
        if (!strcmp(argv[i], "-o") && i + 1 < argc)
            output = argv[++i];
        else if (!strcmp(argv[i], "-e") && i + 1 < argc) {
            explicit_entry = 1;
            entry = argv[++i];
        } else if (*argv[i] == '-')
            fail("unsupported linker option %s", argv[i]);
        else if (count < 1024)
            paths[count++] = argv[i];
        else
            fail("too many linker inputs");
    }
    if (partial && (make_archive || explicit_entry))
        fail("-r cannot be combined with --archive or -e");
    if (!partial)
        demand(entry)->needed = 1;
    for (int j = 0; j < count; j++) {
        char *a = realpath(paths[j], NULL), *b = realpath(output, NULL);
        if (a && b && !strcmp(a, b))
            fail("output matches input");
        free(a);
        free(b);
        Input *f = read_input(paths[j]);
        if (make_archive || partial) {
            parse_object(f);
            *tail = f;
            tail = &f->next;
        } else
            tail = select_inputs(tail, f);
    }
    if (!files)
        fail("expected ELF object files");
    if (partial) {
        relocatable(files, output);
        return 0;
    }
    if (make_archive) {
        archive(files, output);
        return 0;
    }
    write_le(&image, 0, PAGE);
    layout(files, EXECUTABLE, 0);
    int text_end = image.len;
    pad(&image, PAGE);
    int rodata = image.len;
    layout(files, READ_ONLY, 0);
    pad(&image, PAGE);
    int data = image.len;
    layout(files, WRITABLE, 0);
    layout_tls(files);
    for (Input *f = files; f; f = f->next)
        collect(f);
    prepare_got(files);
    memory_end = layout(files, ZERO_DATA, image.len);
    bind_addresses();
    for (Input *f = files; f; f = f->next)
        relocate(f);
    Entry *start = lookup(entry, 0);
    if (!start)
        fail("undefined entry %s", entry);
    if (memory_end == data) {
        write_le(&image, 0, 1);
        memory_end++;
    }
    executable(start->addr, text_end, rodata, data, output);
    return 0;
}
