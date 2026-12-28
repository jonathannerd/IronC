#include "iron.h"
static void line(char *s, ...) {
    va_list ap;
    va_start(ap, s);
    vfprintf(out, s, ap);
    va_end(ap);
    fputc('\n', out);
}
static char *mangle(Symbol *s) {
    return darwin ? fmt("_%s", s->name) : s->name;
}
static char *reg(int size) {
    if (size == 1)
        return "%al";
    if (size == 2)
        return "%ax";
    if (size == 4)
        return "%eax";
    return "%rax";
}
static void widen(Type *t) {
    if (t->kind == RECORD || t->kind == REAL)
        return;
    if (t->boolean) {
        line("  testq %%rax, %%rax");
        line("  setne %%al");
    }
    if (t->size == 1)
        line("  mov%cbq %%al, %%rax", t->uns ? 'z' : 's');
    if (t->size == 2)
        line("  mov%cwq %%ax, %%rax", t->uns ? 'z' : 's');
    if (t->size == 4)
        line(t->uns ? "  movl %%eax, %%eax" : "  movslq %%eax, %%rax");
}
static char *gp[] = {"%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9"};
// Allocate complete arguments. If either register bank is exhausted the
// entire aggregate moves to the stack and neither bank advances.
typedef struct Abi Abi;
struct Abi {
    int gp, fp, stack;
};
typedef struct Place Place;
struct Place {
    int count, cls[2], index[2], memory, offset;
};
static void classify(Type *t, int off, int *cls) {
    if (t->kind == RECORD) {
        for (Field *f = t->fields; f; f = f->next)
            classify(f->type, off + f->offset, cls);
    } else if (t->kind == ARRAY) {
        for (int i = 0; i < t->len; i++)
            classify(t->base, off + i * t->base->size, cls);
    } else if (t->kind != REAL || !cls[off / 8])
        cls[off / 8] = t->kind == REAL ? 2 : 1;
}
static Place *place(Abi *a, Type *t) {
    Place *p = alloc(sizeof(Place));
    p->count = (t->size + 7) / 8;
    int g = a->gp, f = a->fp;
    if (p->count <= 2) {
        classify(t, 0, p->cls);
        for (int i = 0; i < p->count; i++)
            p->index[i] = p->cls[i] == 2 ? f++ : g++;
    }
    if (p->count > 2 || g > 6 || f > 8) {
        if (t->align > 8)
            a->stack = align_up(a->stack, 2);
        p->memory = 1;
        p->offset = a->stack;
        a->stack += p->count;
    } else {
        a->gp = g;
        a->fp = f;
    }
    return p;
}
static char *bank(Place *p, int k, int result) {
    int j = p->index[k];
    if (p->cls[k] == 2)
        return fmt("%%xmm%d", j);
    if (result)
        return j ? "%rdx" : "%rax";
    return gp[j];
}
static void arguments(Function *f) {
    Abi a = {0};
    if (f->sret) {
        line("  movq %%rdi, -%d(%%rbp)", f->sret);
        a.gp = 1;
    }
    for (Symbol *s = f->params; s; s = s->param) {
        Place *p = place(&a, s->type);
        for (int k = 0; k < p->count; k++) {
            if (p->memory)
                line("  movq %d(%%rbp), %%rax", 16 + 8 * (p->offset + k));
            else
                line("  movq %s, %%rax", bank(p, k, 0));
            line("  mov %s, -%d(%%rbp)", reg(s->type->kind == RECORD ? 8 : s->type->size),
                 s->offset - 8 * k);
        }
    }
    f->ngp = a.gp;
    f->nfp = a.fp;
    f->nstack = a.stack;
}
static char *home(int v);
static void call(Inst *i) {
    Abi a = {0};
    if (i->type->kind == RECORD && i->type->size > 16) {
        line("  leaq -%d(%%rbp), %%rdi", i->result);
        a.gp = 1;
    }
    Place **places = alloc(i->argc * sizeof(Place *));
    for (int j = 0; j < i->argc; j++)
        places[j] = place(&a, i->types[j]);
    int bytes = align_up(a.stack * 8, 16);
    if (bytes)
        line("  subq $%d, %%rsp", bytes);
    for (int j = 0; j < i->argc; j++) {
        Place *p = places[j];
        int rec = i->types[j]->kind == RECORD;
        if (rec)
            line("  movq %s, %%r10", home(i->args[j]));
        for (int k = 0; k < p->count; k++) {
            char *src = rec ? fmt("%d(%%r10)", k * 8) : home(i->args[j]);
            if (p->memory) {
                line("  movq %s, %%rax", src);
                line("  movq %%rax, %d(%%rsp)", (p->offset + k) * 8);
            } else
                line("  movq %s, %s", src, bank(p, k, 0));
        }
    }
    line("  movl $%d, %%eax", a.fp);
    line("  call *%s", home(i->x));
    if (bytes)
        line("  addq $%d, %%rsp", bytes);
    if (i->type->kind == REAL)
        line("  movq %%xmm0, %%rax");
    if (i->type->kind == RECORD) {
        Abi ret = {0};
        Place *p = place(&ret, i->type);
        if (!p->memory) {
            for (int j = 0; j < p->count; j++)
                line("  movq %s, -%d(%%rbp)", bank(p, j, 1), i->result - j * 8);
        }
        line("  leaq -%d(%%rbp), %%rax", i->result);
    }
}
static void result_code(Inst *i, Function *f) {
    if (i->type->kind == REAL)
        line("  movq %%rax, %%xmm0");
    if (i->type->kind == RECORD && i->x) {
        Abi ret = {0};
        Place *p = place(&ret, i->type);
        if (p->memory) {
            line("  movq %%rax, %%rsi");
            line("  movq -%d(%%rbp), %%rdi", f->sret);
            line("  movq %%rdi, %%rax");
            line("  movl $%d, %%ecx", i->type->size);
            line("  rep movsb");
        } else {
            line("  movq %%rax, %%r10");
            for (int j = 0; j < p->count; j++)
                line("  movq %d(%%r10), %s", 8 * j, bank(p, j, 1));
        }
    }
    line("  leave");
    line("  ret");
}
static void floating(Inst *i) {
    char *s = i->from->size == 4 ? "ss" : "sd";
    char *d = i->type->size == 4 ? "ss" : "sd";
    int op = i->op;
    line("  movq %%rax, %%xmm0");
    if (op == FNEG) {
        line("  btcq $%d, %%rax", i->type->size * 8 - 1);
        return;
    }
    if (op == CAST) {
        if (i->from->kind != REAL) {
            if (i->from->size == 8 && i->from->uns) {
                int small = label(), done = label();
                line("  testq %%rax, %%rax");
                line("  jns L%d", small);
                line("  movq %%rax, %%rcx");
                line("  andl $1, %%ecx");
                line("  shrq $1, %%rax");
                line("  orq %%rcx, %%rax");
                line("  cvtsi2%sq %%rax, %%xmm0", d);
                line("  add%s %%xmm0, %%xmm0", d);
                line("  jmp L%d", done);
                line("L%d:", small);
                line("  cvtsi2%sq %%rax, %%xmm0", d);
                line("L%d:", done);
            } else
                line("  cvtsi2%sq %%rax, %%xmm0", d);
        } else if (i->type->boolean) {
            line(i->from->size == 4 ? "  shll $1, %%eax" : "  shlq $1, %%rax");
            return;
        } else if (i->type->kind != REAL) {
            if (i->type->size == 8 && i->type->uns) {
                int small = label(), done = label();
                line("  movabsq $%ld, %%rax",
                     i->from->size == 4 ? 0x5f000000L : 0x43e0000000000000L);
                line("  movq %%rax, %%xmm1");
                line("  ucomi%s %%xmm1, %%xmm0", s);
                line("  jb L%d", small);
                line("  sub%s %%xmm1, %%xmm0", s);
                line("  cvtt%s2siq %%xmm0, %%rax", s);
                line("  btsq $63, %%rax");
                line("  jmp L%d", done);
                line("L%d:", small);
                line("  cvtt%s2siq %%xmm0, %%rax", s);
                line("L%d:", done);
            } else
                line("  cvtt%s2siq %%xmm0, %%rax", s);
            return;
        } else if (i->from->size != i->type->size)
            line("  cvt%s2%s %%xmm0, %%xmm0", s, d);
    } else {
        line("  movq %%rcx, %%xmm1");
        if (op == '+')
            line("  add%s %%xmm1, %%xmm0", s);
        else if (op == '-')
            line("  sub%s %%xmm1, %%xmm0", s);
        else if (op == '*')
            line("  mul%s %%xmm1, %%xmm0", s);
        else if (op == '/')
            line("  div%s %%xmm1, %%xmm0", s);
        else {
            line("  ucomi%s %%xmm1, %%xmm0", s);
            char *cc = op == EQ    ? "e"
                       : op == NE  ? "ne"
                       : op == '<' ? "b"
                       : op == '>' ? "a"
                       : op == LE  ? "be"
                                   : "ae";
            line("  set%s %%al", cc);
            line(op == NE ? "  setp %%cl" : "  setnp %%cl");
            line(op == NE ? "  orb %%cl, %%al" : "  andb %%cl, %%al");
            line("  movzbq %%al, %%rax");
            return;
        }
    }
    line("  movq %%xmm0, %%rax");
}
static Function *current;
static void va_start_code(void) {
    line("  movl $%d, (%%rax)", current->ngp * 8);
    line("  movl $%d, 4(%%rax)", 48 + current->nfp * 16);
    line("  leaq %d(%%rbp), %%rcx", 16 + current->nstack * 8);
    line("  movq %%rcx, 8(%%rax)");
    line("  leaq -%d(%%rbp), %%rcx", current->save);
    line("  movq %%rcx, 16(%%rax)");
}
static void va_record(Inst *i) {
    Abi a = {0};
    Place *p = place(&a, i->type);
    int stack = label(), done = label();
    if (!p->memory) {
        // Do not advance either cursor unless both classes fit.
        if (a.gp) {
            line("  cmpl $%d, (%%rax)", 48 - 8 * a.gp);
            line("  ja L%d", stack);
        }
        if (a.fp) {
            line("  cmpl $%d, 4(%%rax)", 176 - 16 * a.fp);
            line("  ja L%d", stack);
        }
        for (int k = 0; k < p->count; k++) {
            int fp = p->cls[k] == 2;
            int offset = fp ? 4 : 0;
            line("  movl %d(%%rax), %%ecx", offset);
            line("  addq 16(%%rax), %%rcx");
            line("  movq (%%rcx), %%rdx");
            line("  movq %%rdx, -%d(%%rbp)", i->result - k * 8);
            line("  addl $%d, %d(%%rax)", fp ? 16 : 8, offset);
        }
        line("  leaq -%d(%%rbp), %%rax", i->result);
        line("  jmp L%d", done);
    }
    line("L%d:", stack);
    line("  movq 8(%%rax), %%rcx");
    if (i->type->align > 8) {
        line("  addq $15, %%rcx");
        line("  andq $-16, %%rcx");
    }
    line("  leaq %d(%%rcx), %%rdx", p->count * 8);
    line("  movq %%rdx, 8(%%rax)");
    line("  movq %%rcx, %%rax");
    line("L%d:", done);
}
static void va_arg_code(Type *t) {
    int stack = label(), done = label();
    int fp = t->kind == REAL;
    int offset = fp ? 4 : 0;
    line("  movl %d(%%rax), %%ecx", offset);
    line("  cmpl $%d, %%ecx", fp ? 176 : 48);
    line("  jae L%d", stack);
    line("  addq 16(%%rax), %%rcx");
    line("  addl $%d, %d(%%rax)", fp ? 16 : 8, offset);
    line("  jmp L%d", done);
    line("L%d:", stack);
    line("  movq 8(%%rax), %%rcx");
    line("  addq $8, 8(%%rax)");
    line("L%d:", done);
    line("  movq (%%rcx), %%rax");
}
static char *home(int v) {
    static char *scratch[] = {NULL, "%r8", "%r9", "%r10", "%r11"};
    if (current->reg && current->reg[v / 8])
        return scratch[current->reg[v / 8]];
    int offset = current->homes ? current->homes[v / 8] : v;
    if (!offset || (current->homes && offset > current->frame))
        fail("missing frame home for v%d in %s", v, current->name);
    return fmt("-%d(%%rbp)", offset);
}
static void instruction(Inst *i) {
    int op = i->op;
    if (op == LABEL) {
        line("L%d:", i->yes);
        return;
    }
    if (op == JUMP) {
        line("  jmp L%d", i->yes);
        return;
    }
    if (i->x && op != CALL)
        line("  movq %s, %%rax", home(i->x));
    if (i->y)
        line("  movq %s, %%rcx", home(i->y));
    if (op == BR) {
        if (i->type->kind == REAL)
            line(i->type->size == 4 ? "  shll $1, %%eax" : "  shlq $1, %%rax");
        line("  testq %%rax, %%rax");
        line("  jne L%d", i->yes);
        line("  jmp L%d", i->no);
        return;
    }
    if (op == STACK_ALLOC || op == STACK_MARK) {
        // Fixed-size homes and the saved pointer stay relative to rbp.
        line("  movq %%rsp, -%d(%%rbp)", i->sym->saved_stack);
        if (op == STACK_MARK)
            return;
        line("  addq $15, %%rax");
        line("  andq $-16, %%rax");
        line("  subq %%rax, %%rsp");
        line("  movq %%rsp, -%d(%%rbp)", i->sym->offset);
        return;
    }
    if (op == STACK_RESTORE) {
        line("  movq -%d(%%rbp), %%rsp", i->sym->saved_stack);
        return;
    }
    if (op == RET) {
        result_code(i, current);
        return;
    }
    int u = i->from && i->from->uns;
    if (op == VASTART) {
        va_start_code();
        return;
    }
    if (op == VAARG && i->type->kind == RECORD)
        va_record(i);
    else if (op == VAARG)
        va_arg_code(i->type);
    else if (op == NUM)
        line("  movabsq $%ld, %%rax", i->val);
    else if (op == ADDR) {
        Symbol *s = i->sym;
        if (s->local)
            line("  leaq -%d(%%rbp), %%rax", s->offset);
        else if (s->internal || s->defined)
            line("  leaq %s(%%rip), %%rax", mangle(s));
        else
            line("  movq %s@GOTPCREL(%%rip), %%rax", mangle(s));
    } else if (op == LOAD)
        line("  mov (%%rax), %s", reg(i->type->size));
    else if (op == ZERO) {
        line("  movq %%rax, %%rdi");
        line("  movl $%d, %%ecx", i->type->size);
        line("  xorl %%eax, %%eax");
        line("  rep stosb");
        return;
    } else if (op == STORE && i->type->atomic) {
        line(i->type->size == 8 ? "  xchgq %%rcx, (%%rax)" : "  xchgl %%ecx, (%%rax)");
        return;
    } else if (op == FETCH || op == EXCHANGE) {
        if (op == FETCH)
            line(i->type->size == 8 ? "  lock xaddq %%rcx, (%%rax)"
                                    : "  lock xaddl %%ecx, (%%rax)");
        else
            line(i->type->size == 8 ? "  xchgq %%rcx, (%%rax)" : "  xchgl %%ecx, (%%rax)");
        line("  movq %%rcx, %%rax");
    } else if (op == COMPARE) {
        int done = label();
        int wide = i->from->size == 8;
        line("  movq %%rax, %%rdi");
        line("  movq %s, %%rdx", home(i->args[0]));
        line("  mov (%%rdx), %s", reg(i->from->size));
        line(wide ? "  lock cmpxchgq %%rcx, (%%rdi)" : "  lock cmpxchgl %%ecx, (%%rdi)");
        line("  je L%d", done);
        line("  mov %s, (%%rdx)", reg(i->from->size));
        line("L%d:", done);
        line("  sete %%al");
        line("  movzbq %%al, %%rax");
    } else if (op == STORE && i->type->kind == RECORD) {
        line("  movq %%rax, %%rdi");
        line("  movq %%rcx, %%rsi");
        line("  movl $%d, %%ecx", i->type->size);
        line("  rep movsb");
        return;
    } else if (op == STORE) {
        line("  xchgq %%rax, %%rcx");
        line("  mov %s, (%%rcx)", reg(i->type->size));
        return;
    } else if (op == CALL)
        call(i);
    else if (i->from && (i->from->kind == REAL || i->type->kind == REAL))
        floating(i);
    else if (op == '+')
        line("  addq %%rcx, %%rax");
    else if (op == '-')
        line("  subq %%rcx, %%rax");
    else if (op == '*')
        line("  imulq %%rcx, %%rax");
    else if (op == '/' || op == '%') {
        line(u ? "  xorq %%rdx, %%rdx" : "  cqto");
        line(u ? "  divq %%rcx" : "  idivq %%rcx");
        if (op == '%')
            line("  movq %%rdx, %%rax");
    } else if (op == '&')
        line("  andq %%rcx, %%rax");
    else if (op == '|')
        line("  orq %%rcx, %%rax");
    else if (op == '^')
        line("  xorq %%rcx, %%rax");
    else if (op == SHL)
        line("  shlq %%cl, %%rax");
    else if (op == SHR)
        line(u ? "  shrq %%cl, %%rax" : "  sarq %%cl, %%rax");
    else if (op != CAST && op != MOVE) {
        char *cc = NULL;
        if (op == EQ)
            cc = "e";
        if (op == NE)
            cc = "ne";
        if (op == '<')
            cc = u ? "b" : "l";
        if (op == '>')
            cc = u ? "a" : "g";
        if (op == LE)
            cc = u ? "be" : "le";
        if (op == GE)
            cc = u ? "ae" : "ge";
        if (!cc)
            fail("unimplemented operation %d", op);
        line("  cmpq %%rcx, %%rax");
        line("  set%s %%al", cc);
        line("  movzbq %%al, %%rax");
    }
    if (i->type->boolean && (op == LOAD || op == CALL))
        line("  movzbq %%al, %%rax");
    widen(i->type);
    line("  movq %%rax, %s", home(i->dst));
}
void assembly(Function *f) {
    line(".data");
    for (Symbol *s = globals; s; s = s->next) {
        if (!s->defined || s->type->kind == FUNC)
            continue;
        if (!s->internal)
            line(".globl %s", mangle(s));
        line(".balign %d", s->type->align);
        line("%s:", mangle(s));
        if (s->bytes) {
            for (int j = 0; j < s->type->size; j++) {
                Reloc *r = s->relocs;
                while (r && r->offset != j)
                    r = r->next;
                if (r) {
                    line("  .quad %s%+ld", mangle(r->sym), r->addend);
                    j += 7;
                } else
                    line("  .byte %d", (unsigned char)s->bytes[j]);
            }
        } else
            line("  .zero %d", s->type->size);
    }
    line(".text");
    for (; f; f = f->next) {
        char *name = mangle(f->sym);
        if (!f->sym->internal)
            line(".globl %s", name);
        line("%s:", name);
        line("  pushq %%rbp");
        line("  movq %%rsp, %%rbp");
        line("  subq $%d, %%rsp", align_up(f->homes ? f->frame : f->slots, 16));
        current = f;
        if (f->save) {
            for (int k = 0; k < 6; k++)
                line("  movq %s, -%d(%%rbp)", gp[k], f->save - 8 * k);
            for (int k = 0; k < 8; k++)
                line("  movaps %%xmm%d, -%d(%%rbp)", k, f->save - 48 - 16 * k);
        }
        arguments(f);
        for (Inst *i = f->first; i; i = i->next)
            instruction(i);
    }
    if (!darwin)
        line(".section .note.GNU-stack,\"\",@progbits");
}
