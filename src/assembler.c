#include "object.h"

// AT&T syntax for the forms emitted by x86.c. Parse an operand once,
// then share the REX, ModR/M, SIB and displacement encoders.
enum { NONE, REG, MEM, IMM, DIRECT, RIP, FS_SLOT };
typedef struct Operand Operand;
struct Operand {
    int kind, r, width, xmm, indirect, got;
    int index, scale;
    long val;
    Name *sym;
};
static Object *obj;
static Buffer *section_data;
static char *filename, *cursor;
static int lineno, mac_target;
static void bad(char *what) {
    fail("%s:%d:1: %s near '%.50s'", filename, lineno, what, cursor);
}
static int eq(char *a, char *b) {
    return !strcmp(a, b);
}
static void spaces(void) {
    while (isspace((unsigned char)*cursor))
        cursor++;
}
static int eat(char c) {
    spaces();
    if (*cursor != c)
        return 0;
    cursor++;
    return 1;
}
static char *word(void) {
    spaces();
    if (*cursor == '"') {
        char *s = ++cursor;
        while (*cursor && *cursor != '"' && *cursor != '\n' && *cursor != '\\')
            cursor++;
        if (*cursor != '"' || cursor == s)
            bad("invalid quoted symbol");
        char *name = slice(s, cursor - s);
        cursor++;
        return name;
    }
    char *start = cursor;
    while (isalnum((unsigned char)*cursor) || *cursor == '_' || *cursor == '.' || *cursor == '$')
        cursor++;
    if (start == cursor)
        bad("expected word");
    return slice(start, cursor - start);
}
static long integer(void) {
    spaces();
    char *s = cursor;
    long x = strtol(cursor, &cursor, 0);
    if (cursor == s)
        bad("expected integer");
    return x;
}
static Name *intern(char *s) {
    unsigned h = 0;
    for (char *p = s; *p; p++)
        h = h * 31 + *p;
    h %= 1024;
    for (Name *n = obj->bucket[h]; n; n = n->hash_next)
        if (eq(s, n->s))
            return n;
    Name *n = alloc(sizeof(Name));
    n->s = s;
    n->next = obj->names;
    obj->names = n;
    n->hash_next = obj->bucket[h];
    obj->bucket[h] = n;
    return n;
}
static void put(int x) {
    write_le(section_data, x, 1);
}
static void fix(Name *sym, int kind, long addend) {
    Fix *f = alloc(sizeof(Fix));
    f->name = sym;
    f->kind = kind;
    f->section = obj->section;
    f->offset = section_data->len;
    f->addend = addend;
    f->next = obj->fixups;
    obj->fixups = f;
    write_le(section_data, 0, kind == ABS64 ? 8 : 4);
}
static void reg_name(Operand *op) {
    static char *names[] = {"rax",  "rcx",  "rdx",  "rbx",  "rsp",  "rbp", "rsi", "rdi", "r8",
                            "r9",   "r10",  "r11",  "r12",  "r13",  "r14", "r15", "eax", "ecx",
                            "edx",  "ebx",  "esp",  "ebp",  "esi",  "edi", "r8d", "r9d", "r10d",
                            "r11d", "r12d", "r13d", "r14d", "r15d", "ax",  "cx",  "dx",  "bx",
                            "sp",   "bp",   "si",   "di",   "al",   "cl",  "dl",  "bl",  NULL};
    char *s = word();
    for (int j = 0; names[j]; j++) {
        if (eq(names[j], s)) {
            op->r = j < 32 ? j % 16 : j % 8;
            op->width = j < 16 ? 8 : j < 32 ? 4 : j < 40 ? 2 : 1;
            return;
        }
    }
    if (!strncmp(s, "xmm", 3) && isdigit((unsigned char)s[3]) && !s[4]) {
        op->r = s[3] - '0';
        op->xmm = 1;
        op->width = 16;
        return;
    }
    bad("unknown register");
}
static Operand *operand(void) {
    Operand *o = alloc(sizeof(Operand));
    o->index = 4; // SIB without an index. REX.X distinguishes r12.
    o->indirect = eat('*');
    if (eat('$')) {
        o->kind = IMM;
        o->val = integer();
        return o;
    }
    if (eat('%')) {
        if (!strncmp(cursor, "fs:", 3)) {
            cursor += 3;
            if (integer() != 0)
                bad("expected thread pointer at FS offset zero");
            o->kind = FS_SLOT;
            obj->uses_tls = 1;
            return o;
        }
        o->kind = REG;
        reg_name(o);
        return o;
    }
    if (*cursor == '"' || isalpha((unsigned char)*cursor) || *cursor == '_' || *cursor == '.') {
        o->sym = intern(word());
        if (eat('@')) {
            char *modifier = word();
            if (eq(modifier, "TPOFF")) {
                if (!eat('(') || !eat('%'))
                    bad("expected TLS base register");
                reg_name(o);
                if (o->xmm || o->width != 8 || !eat(')'))
                    bad("invalid TLS base register");
                o->kind = MEM;
                o->width = 0;
                o->sym->tls = obj->uses_tls = 1;
                return o;
            }
            if (!eq(modifier, "GOTPCREL"))
                bad("unsupported relocation");
            o->got = 1;
        }
        if (!eat('(')) {
            o->kind = DIRECT;
            return o;
        }
        if (!eat('%') || !eq(word(), "rip") || !eat(')'))
            bad("expected RIP-relative address");
        o->kind = RIP;
        return o;
    }
    if (*cursor != '(')
        o->val = integer();
    if (!eat('('))
        bad("expected address");
    if (eat('%')) {
        reg_name(o);
        if (o->width != 8)
            bad("invalid base register");
    } else
        o->r = -1;
    if (eat(',')) {
        Operand index = {0};
        if (!eat('%'))
            bad("expected index register");
        reg_name(&index);
        if (index.width != 8 || index.r == 4)
            bad("invalid index register");
        o->index = index.r;
        if (eat(',')) {
            long n = integer();
            if (n != 1 && n != 2 && n != 4 && n != 8)
                bad("invalid index scale");
            o->scale = n == 8 ? 3 : n == 4 ? 2 : n == 2;
        }
    } else if (o->r < 0)
        bad("expected base or index register");
    if (!eat(')'))
        bad("expected end of address");
    o->kind = MEM;
    o->width = 0;
    return o;
}
static void rex(int wide, int r, int b, int index) {
    int bits = (wide ? 8 : 0) | (r >= 8 ? 4 : 0) | (index >= 8 ? 2 : 0) | (b >= 8 ? 1 : 0);
    if (bits)
        put(64 | bits);
}
static void encode(int prefix, int wide, int opcode, int r, Operand *rm) {
    if (prefix)
        put(prefix);
    rex(wide, r, rm->r, rm->index);
    if (opcode > 255)
        put(opcode >> 8);
    put(opcode);
    int field = (r & 7) << 3, base = rm->r & 7;
    if (rm->kind == REG) {
        put(192 | field | base);
        return;
    }
    if (rm->kind == RIP) {
        put(field | 5);
        fix(rm->sym, rm->got ? GOTPCREL : PC32, -4);
        return;
    }
    if (rm->kind != MEM)
        bad("expected register or memory operand");
    long d = rm->val;
    if (d < -2147483648L || d > 2147483647L)
        bad("displacement out of range");
    int mode = rm->sym ? 2 : !d && base != 5 ? 0 : d >= -128 && d < 128 ? 1 : 2;
    // Mod 00 with SIB base 5 encodes no base, always with disp32.
    // A real rbp/r13 base uses at least a zero disp8 instead.
    int indexed = rm->index != 4;
    int sib = indexed || base == 4;
    if (rm->r < 0) {
        base = 5;
        mode = 0;
    }
    put((mode << 6) | field | (sib ? 4 : base));
    if (sib)
        put((rm->scale << 6) | ((rm->index & 7) << 3) | base);
    if (rm->sym)
        fix(rm->sym, TPOFF32, 0);
    else if (mode || rm->r < 0)
        write_le(section_data, d, mode == 1 ? 1 : 4);
}
static int cond(char *s) {
    static char *codes[] = {"o", "no", "b", "ae", "e", "ne", "be", "a",
                            "s", "ns", "p", "np", "l", "ge", "le", "g"};
    for (int i = 0; i < 16; i++)
        if (eq(codes[i], s))
            return i;
    bad("unknown condition");
    return 0;
}
static void move(char *op, Operand *a, Operand *b) {
    int width = eq(op, "mov") ? (a->width ? a->width : b->width) : eq(op, "movl") ? 4 : 8;
    if (a->kind == FS_SLOT) {
        if (width != 8 || b->kind != REG || b->xmm || b->width != 8)
            bad("thread pointer requires 64-bit destination");
        put(0x64);
        rex(1, b->r, 0, 0);
        put(0x8b);
        put(4 | ((b->r & 7) << 3));
        put(0x25);
        write_le(section_data, 0, 4);
    } else if (a->xmm || b->xmm) {
        if (a->xmm)
            encode(102, 1, 0x0f7e, a->r, b);
        else
            encode(102, 1, 0x0f6e, b->r, a);
    } else if (a->kind == IMM) {
        if (width == 8 && !eq(op, "movabsq") && a->val >= -2147483648L && a->val <= 2147483647L) {
            encode(0, 1, 199, 0, b);
            write_le(section_data, a->val, 4);
        } else if (b->kind == REG) {
            rex(width == 8, 0, b->r, 0);
            put(184 + (b->r & 7));
            write_le(section_data, a->val, width);
        } else {
            encode(0, width == 8, 199, 0, b);
            write_le(section_data, a->val, 4);
        }
    } else if (a->kind == REG)
        encode(width == 2 ? 102 : 0, width == 8, width == 1 ? 136 : 137, a->r, b);
    else if (b->kind == REG)
        encode(width == 2 ? 102 : 0, width == 8, width == 1 ? 138 : 139, b->r, a);
    else
        bad("invalid move");
}
struct Encoding {
    char *op;
    int code, prefix, wide, reverse;
};
static struct Encoding forms[] = {{"leaq", 141, 0, 1, 1},
                                  {"imulq", 0x0faf, 0, 1, 1},
                                  {"xchgb", 134, 0, 0, 0},
                                  {"xchgw", 135, 102, 0, 0},
                                  {"xchgq", 135, 0, 1, 0},
                                  {"xchgl", 135, 0, 0, 0},
                                  {"xaddb", 0x0fc0, 0, 0, 0},
                                  {"xaddw", 0x0fc1, 102, 0, 0},
                                  {"xaddq", 0x0fc1, 0, 1, 0},
                                  {"xaddl", 0x0fc1, 0, 0, 0},
                                  {"cmpxchgb", 0x0fb0, 0, 0, 0},
                                  {"cmpxchgw", 0x0fb1, 102, 0, 0},
                                  {"cmpxchgq", 0x0fb1, 0, 1, 0},
                                  {"cmpxchgl", 0x0fb1, 0, 0, 0},
                                  {"movslq", 99, 0, 1, 1},
                                  {"movzbq", 0x0fb6, 0, 1, 1},
                                  {"movzwq", 0x0fb7, 0, 1, 1},
                                  {"movsbq", 0x0fbe, 0, 1, 1},
                                  {"movswq", 0x0fbf, 0, 1, 1},
                                  {"movaps", 0x0f29, 0, 0, 0},
                                  {"addsd", 0x0f58, 242, 0, 1},
                                  {"addss", 0x0f58, 243, 0, 1},
                                  {"subsd", 0x0f5c, 242, 0, 1},
                                  {"subss", 0x0f5c, 243, 0, 1},
                                  {"mulsd", 0x0f59, 242, 0, 1},
                                  {"mulss", 0x0f59, 243, 0, 1},
                                  {"divsd", 0x0f5e, 242, 0, 1},
                                  {"divss", 0x0f5e, 243, 0, 1},
                                  {"ucomisd", 0x0f2e, 102, 0, 1},
                                  {"ucomiss", 0x0f2e, 0, 0, 1},
                                  {"cvtsi2sdq", 0x0f2a, 242, 1, 1},
                                  {"cvtsi2ssq", 0x0f2a, 243, 1, 1},
                                  {"cvttsd2siq", 0x0f2c, 242, 1, 1},
                                  {"cvttss2siq", 0x0f2c, 243, 1, 1},
                                  {"cvtss2sd", 0x0f5a, 243, 0, 1},
                                  {"cvtsd2ss", 0x0f5a, 242, 0, 1},
                                  {NULL, 0, 0, 0, 0}};
// x87 instructions used by the extended-precision backend. Arithmetic
// uses the implicit pair ST(1), ST(0), with the AT&T mnemonic order.
static int x87(char *op) {
    static struct {
        char *name;
        int code;
    } pair[] = {{"fchs", 0xd9e0},   {"faddp", 0xdec1}, {"fmulp", 0xdec9},  {"fsubp", 0xdee1},
                {"fsubrp", 0xdee9}, {"fdivp", 0xdef1}, {"fdivrp", 0xdef9}, {NULL, 0}};
    for (int j = 0; pair[j].name; j++) {
        if (eq(op, pair[j].name)) {
            put(pair[j].code >> 8);
            put(pair[j].code & 255);
            return 1;
        }
    }
    if (eq(op, "fucomip") || eq(op, "fstp")) {
        int cmp = eq(op, "fucomip");
        if (!eat('%') || !eq(word(), "st") || !eat('(') || integer() != cmp || !eat(')'))
            bad("invalid x87 stack operand");
        if (cmp && (!eat(',') || !eat('%') || !eq(word(), "st")))
            bad("expected %st");
        put(cmp ? 0xdf : 0xdd);
        put(cmp ? 0xe9 : 0xd8);
        return 1;
    }
    static struct {
        char *name;
        int code, field;
    } memory[] = {{"fldt", 0xdb, 5},   {"fstpt", 0xdb, 7}, {"flds", 0xd9, 0},
                  {"fldl", 0xdd, 0},   {"fstps", 0xd9, 3}, {"fstpl", 0xdd, 3},
                  {"fildll", 0xdf, 5}, {"faddl", 0xdc, 0}, {NULL, 0, 0}};
    for (int j = 0; memory[j].name; j++) {
        if (eq(op, memory[j].name)) {
            Operand *a = operand();
            if (a->indirect || (a->kind != MEM && a->kind != RIP))
                bad("expected x87 memory operand");
            encode(0, 0, memory[j].code, memory[j].field, a);
            return 1;
        }
    }
    return 0;
}
static void instruction(char *op) {
    if (*op == 'f' && x87(op))
        return;
    if (eq(op, "ret")) {
        put(195);
        return;
    }
    if (eq(op, "leave")) {
        put(201);
        return;
    }
    if (eq(op, "ud2")) {
        put(15);
        put(11);
        return;
    }
    if (eq(op, "mfence")) {
        put(0x0f);
        put(0xae);
        put(0xf0);
        return;
    }
    if (eq(op, "syscall")) {
        put(15);
        put(5);
        return;
    }
    if (eq(op, "cqto")) {
        put(72);
        put(153);
        return;
    }
    if (eq(op, "rep")) {
        char *s = word();
        if (!eq(s, "movsb") && !eq(s, "stosb"))
            bad("unsupported repeat");
        put(243);
        put(eq(s, "movsb") ? 164 : 170);
        return;
    }
    int locked = eq(op, "lock");
    if (locked) {
        op = word();
        if (strncmp(op, "xadd", 4) && strncmp(op, "cmpxchg", 7))
            bad("invalid lock prefix");
    }
    Operand *a = operand();
    if (eq(op, "cmpxchg16b")) {
        if (a->indirect || (a->kind != MEM && a->kind != RIP))
            bad("cmpxchg16b requires memory destination");
        if (locked)
            put(0xf0);
        encode(0, 1, 0x0fc7, 1, a);
        return;
    }
    if (*op == 'j') {
        if (a->kind != DIRECT)
            bad("expected branch label");
        int short_op = 0xeb;
        if (eq(op, "jmp"))
            put(233);
        else {
            int cc = cond(op + 1);
            put(15);
            put(128 + cc);
            short_op = 0x70 + cc;
        }
        fix(a->sym, PC32, -4);
        obj->fixups->short_opcode = short_op;
        return;
    }
    if (eq(op, "call")) {
        if (a->indirect)
            encode(0, 0, 255, 2, a);
        else if (a->kind == DIRECT) {
            put(232);
            fix(a->sym, PLT32, -4);
        } else
            bad("invalid call");
        return;
    }
    if (eq(op, "pushq") || eq(op, "popq")) {
        if (a->kind != REG || a->width != 8 || a->indirect)
            bad("expected 64-bit register");
        rex(0, 0, a->r, 0);
        put((eq(op, "pushq") ? 80 : 88) + (a->r & 7));
        return;
    }
    if (!strncmp(op, "set", 3)) {
        encode(0, 0, 0x0f90 + cond(op + 3), 0, a);
        return;
    }
    if (eq(op, "idivq") || eq(op, "divq") || eq(op, "negq")) {
        if (a->indirect || (a->kind == REG && a->width != 8))
            bad("expected 64-bit operand");
        encode(0, 1, 247, *op == 'n' ? 3 : *op == 'i' ? 7 : 6, a);
        return;
    }
    if (!eat(','))
        bad("expected second operand");
    Operand *b = operand();
    if (eq(op, "movq") || eq(op, "mov") || eq(op, "movl") || eq(op, "movabsq")) {
        move(op, a, b);
        return;
    }
    // The two-operand immediate spelling multiplies the destination by
    // a sign-extended byte or dword. Both ModRM fields name that register.
    if (eq(op, "imulq") && a->kind == IMM) {
        if (b->kind != REG || b->width != 8 || b->xmm || b->indirect || a->val < -2147483648L ||
            a->val > 2147483647L)
            bad("invalid immediate multiply");
        int small = a->val >= -128 && a->val <= 127;
        encode(0, 1, small ? 107 : 105, b->r, b);
        write_le(section_data, a->val, small ? 1 : 4);
        return;
    }
    for (struct Encoding *e = forms; e->op; e++) {
        if (!eq(op, e->op))
            continue;
        Operand *r = e->reverse ? b : a, *rm = e->reverse ? a : b;
        if (r->kind != REG)
            bad("expected register");
        if (!strncmp(op, "xadd", 4) || !strncmp(op, "cmpxchg", 7) || !strncmp(op, "xchg", 4)) {
            char suffix = op[strlen(op) - 1];
            int width = suffix == 'b' ? 1 : suffix == 'w' ? 2 : suffix == 'l' ? 4 : 8;
            if (r->width != width || (rm->kind == REG && rm->width != width))
                bad("atomic register width mismatch");
            if (locked && rm->kind != MEM && rm->kind != RIP)
                bad("lock requires memory destination");
        }
        // Match the platform assembler's operand-size, lock, REX order.
        if (e->prefix)
            put(e->prefix);
        if (locked)
            put(240);
        encode(0, e->wide, e->code, r->r, rm);
        return;
    }
    if (eq(op, "btcq") || eq(op, "btsq")) {
        if (a->kind != IMM)
            bad("expected bit number");
        encode(0, 1, 0x0fba, op[2] == 'c' ? 7 : 5, b);
        put(a->val);
        return;
    }
    int n = strlen(op);
    if (n != 4 && n != 3 && n != 5)
        bad("unknown opcode");
    char suffix = op[n - 1];
    if (suffix != 'q' && suffix != 'l' && suffix != 'b')
        bad("unknown width");
    char *base = slice(op, n - 1);
    int wide = suffix == 'q', byte = suffix == 'b';
    if (eq(base, "shl") || eq(base, "shr") || eq(base, "sar")) {
        int ext = eq(base, "shl") ? 4 : eq(base, "shr") ? 5 : 7;
        if (a->kind != IMM && (a->kind != REG || a->r != 1 || a->width != 1))
            bad("invalid shift count");
        encode(0, wide, a->kind == IMM ? 193 : 211, ext, b);
        if (a->kind == IMM)
            put(a->val);
        return;
    }
    if (eq(base, "test")) {
        if (a->kind != REG)
            bad("expected register");
        encode(0, wide, byte ? 132 : 133, a->r, b);
        return;
    }
    static char *binary[] = {"add", "or", "adc", "sbb", "and", "sub", "xor", "cmp"};
    for (int j = 0; j < 8; j++) {
        if (!eq(base, binary[j]))
            continue;
        if (a->kind == IMM) {
            int small = a->val >= -128 && a->val < 128;
            encode(0, wide, byte ? 128 : small ? 131 : 129, j, b);
            write_le(section_data, a->val, byte || small ? 1 : 4);
        } else if (a->kind == REG)
            encode(0, wide, j * 8 + !byte, a->r, b);
        else if (b->kind == REG)
            encode(0, wide, j * 8 + 2 + !byte, b->r, a);
        else
            bad("expected register or immediate");
        return;
    }
    bad("unsupported instruction");
}
static int zero_section(void) {
    return obj->section == BSS || obj->section == TBSS;
}
static void select_bss(int kind) {
    obj->section = kind;
    if (kind == TBSS)
        obj->uses_tbss = obj->uses_tls = 1;
    else
        obj->uses_bss = 1;
    section_data = &obj->sections[kind];
}
// NOBITS storage has a logical extent but no backing byte buffer.
static void zero_extent(int n) {
    if (n > 100000000 - section_data->len)
        bad("BSS exceeds size limit");
    section_data->len += n;
}
static void directive(char *op) {
    if (eq(op, ".text") || eq(op, ".data")) {
        obj->section = eq(op, ".text") ? TEXT : DATA;
        section_data = &obj->sections[obj->section];
    } else if (eq(op, ".bss"))
        select_bss(BSS);
    else if (eq(op, ".tbss"))
        select_bss(TBSS);
    else if (eq(op, ".globl"))
        intern(word())->global = 1;
    else if (eq(op, ".comm")) {
        Name *n = intern(word());
        if (n->section || n->weak || !eat(','))
            bad("invalid common declaration");
        long size = integer();
        if (size < 0 || size > 100000000)
            bad("invalid common size");
        long align = 1;
        if (eat(','))
            align = integer();
        if (align < 1 || align > 4096 || (align & (align - 1)))
            bad("invalid common alignment");
        n->section = SHN_COMMON;
        n->global = 1;
        n->offset = align;
        n->common_size = size;
    } else if (eq(op, ".weak")) {
        Name *n = intern(word());
        if (n->section == SHN_COMMON)
            bad("common symbol cannot be weak");
        n->global = n->weak = 1;
    } else if (eq(op, ".balign")) {
        long a = integer();
        if (a <= 0 || a > (mac_target ? 64 : 4096) || (a & (a - 1)))
            bad("bad section alignment");
        if (zero_section())
            zero_extent(align_up(section_data->len, a) - section_data->len);
        else
            pad(section_data, a);
        if (a > obj->align[obj->section])
            obj->align[obj->section] = a;
    } else if (eq(op, ".byte")) {
        if (zero_section())
            bad("initialized data in BSS");
        do {
            write_le(section_data, integer(), 1);
        } while (eat(','));
    } else if (eq(op, ".zero")) {
        long n = integer();
        if (n < 0 || n > 100000000)
            bad("bad .zero size");
        if (zero_section())
            zero_extent(n);
        else
            write_le(section_data, 0, n);
    } else if (eq(op, ".quad")) {
        if (zero_section())
            bad("initialized data in BSS");
        spaces();
        if (isdigit((unsigned char)*cursor) || *cursor == '-')
            write_le(section_data, integer(), 8);
        else {
            Name *s = intern(word());
            spaces();
            long add = (*cursor == '+' || *cursor == '-') ? integer() : 0;
            fix(s, ABS64, add);
        }
    } else if (eq(op, ".section")) {
        spaces();
        char *ro = mac_target ? "__TEXT,__const" : ".rodata";
        if (!strncmp(cursor, ro, strlen(ro))) {
            cursor += strlen(ro);
            char *flags = ",\"a\",@progbits";
            if (!mac_target && !strncmp(cursor, flags, strlen(flags)))
                cursor += strlen(flags);
            obj->uses_rodata = 1;
            obj->section = RODATA;
            section_data = &obj->sections[RODATA];
            return;
        }
        char *bss = ".bss,\"aw\",@nobits";
        if (!strncmp(cursor, bss, strlen(bss))) {
            select_bss(BSS);
            cursor += strlen(bss);
            return;
        }
        char *tbss = ".tbss,\"awT\",@nobits";
        if (!strncmp(cursor, tbss, strlen(tbss))) {
            select_bss(TBSS);
            cursor += strlen(tbss);
            return;
        }
        char *tls = ".tdata,\"awT\",@progbits";
        if (!strncmp(cursor, tls, strlen(tls))) {
            obj->section = TDATA;
            obj->uses_tls = 1;
            section_data = &obj->sections[TDATA];
            cursor += strlen(tls);
            return;
        }
        spaces();
        if (strncmp(cursor, ".note.GNU-stack,\"\",@progbits",
                    strlen(".note.GNU-stack,\"\",@progbits")))
            bad("unsupported section");
        cursor += strlen(".note.GNU-stack,\"\",@progbits");
    } else
        bad("unsupported directive");
}
static void parse_line(void) {
    spaces();
    if (!*cursor || *cursor == '#')
        return;
    char *op = word();
    if (eat(':')) {
        Name *n = intern(op);
        if (n->section)
            bad("duplicate symbol");
        n->section = obj->section;
        if (n->section == TDATA || n->section == TBSS)
            n->tls = 1;
        n->offset = section_data->len;
    } else if (*op == '.')
        directive(op);
    else if (zero_section())
        bad("instruction in BSS");
    else if (obj->section == RODATA)
        bad("instruction in read-only data");
    else
        instruction(op);
    spaces();
    if (*cursor && *cursor != '#')
        bad("trailing input");
}
// Original text offsets stay valid until every branch has its final width.
// A short jump saves three bytes for JMP and four for a conditional jump.
typedef struct {
    Fix *fix;
    int end, saved;
} Branch;
static int saving(Fix *f) {
    return f->short_opcode ? (f->short_opcode == 0xeb ? 3 : 4) : 0;
}
static int compact_offset(Branch *jumps, int count, int old) {
    int lo = 0, hi = count;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        if (jumps[mid].end <= old)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo ? old - jumps[lo - 1].saved : old;
}
static void relax_branches(void) {
    // Shrinking across an alignment directive may require growing its pad.
    // Keep the original layout when the text has an explicit alignment.
    if (obj->align[TEXT] > 1)
        return;
    int count = 0;
    for (Fix *f = obj->fixups; f; f = f->next) {
        if (f->section != TEXT || f->name->section != TEXT || f->name->global)
            f->short_opcode = 0;
        if (f->short_opcode)
            count++;
    }
    if (!count)
        return;
    Branch *jumps = alloc(count * sizeof(Branch));
    int j = count;
    for (Fix *f = obj->fixups; f; f = f->next) {
        if (!f->short_opcode)
            continue;
        jumps[--j].fix = f;
        jumps[j].end = f->offset + 4;
    }
    // Start short. Lengthening an out-of-range jump can only increase
    // distances across it, so each jump changes width at most once.
    int changed;
    do {
        int total = 0;
        for (int i = 0; i < count; i++) {
            total += saving(jumps[i].fix);
            jumps[i].saved = total;
        }
        changed = 0;
        for (int i = 0; i < count; i++) {
            Branch *b = &jumps[i];
            Fix *f = b->fix;
            if (!f->short_opcode)
                continue;
            int target = compact_offset(jumps, count, f->name->offset);
            int disp = target - (b->end - b->saved);
            if (disp < -128 || disp > 127) {
                f->short_opcode = 0;
                changed = 1;
            }
        }
    } while (changed);
    if (!jumps[count - 1].saved)
        return;
    Buffer *text = &obj->sections[TEXT];
    int src = 0, dst = 0;
    for (int i = 0; i < count; i++) {
        Branch *b = &jumps[i];
        Fix *f = b->fix;
        if (!f->short_opcode)
            continue;
        int span = b->end - 2 - saving(f) - src;
        memmove(text->data + dst, text->data + src, span);
        dst += span;
        int target = compact_offset(jumps, count, f->name->offset);
        text->data[dst] = f->short_opcode;
        text->data[dst + 1] = target - (dst + 2);
        dst += 2;
        src = b->end;
    }
    memmove(text->data + dst, text->data + src, text->len - src);
    text->len -= src - dst;
    for (Name *n = obj->names; n; n = n->next)
        if (n->section == TEXT)
            n->offset = compact_offset(jumps, count, n->offset);
    Fix **link = &obj->fixups;
    while (*link) {
        Fix *f = *link;
        if (f->short_opcode)
            *link = f->next;
        else {
            if (f->section == TEXT)
                f->offset = compact_offset(jumps, count, f->offset);
            link = &f->next;
        }
    }
}
// Relaxed branches and same-section PC-relative fixups need only a
// section offset. An absolute or cross-section reference still needs a
// symbol table entry, even when its target has a temporary name.
static void omit_temporary_labels(int mac) {
    for (Fix *r = obj->fixups; r; r = r->next)
        if (r->kind != PC32 || r->name->section != r->section || r->name->global)
            r->name->referenced = 1;
    for (Name **p = &obj->names; *p;) {
        Name *n = *p;
        int temporary = mac ? n->s[0] == 'L' && isdigit((unsigned char)n->s[1])
                            : n->s[0] == '.' && n->s[1] == 'L';
        if (temporary && n->section && !n->global && !n->referenced)
            *p = n->next;
        else
            p = &n->next;
    }
}
void assemble_object(char *input, char *output, int mac) {
    filename = input;
    lineno = 0;
    FILE *f = fopen(input, "r");
    if (!f)
        fail("cannot read assembly %s", input);
    obj = alloc(sizeof(Object));
    mac_target = mac;
    obj->section = TEXT;
    for (int i = TEXT; i <= RODATA; i++)
        obj->align[i] = 1;
    section_data = &obj->sections[TEXT];
    char line[8192];
    while (fgets(line, sizeof(line), f)) {
        lineno++;
        cursor = line;
        if (!strchr(line, '\n') && strlen(line) == sizeof(line) - 1)
            bad("line too long");
        parse_line();
    }
    if (ferror(f) || fclose(f))
        fail("cannot read assembly");
    relax_branches();
    omit_temporary_labels(mac);
    if (obj->uses_bss && mac)
        fail("BSS assembly requires ELF output");
    if (obj->uses_tls && mac)
        fail("TLS assembly requires ELF output");
    if (mac)
        for (Name *n = obj->names; n; n = n->next) {
            if (n->weak)
                fail("weak symbols require ELF output");
            if (n->section == SHN_COMMON)
                fail("common symbols require ELF output");
        }
    if (mac)
        write_macho(obj, output);
    else
        write_object(obj, output);
}
