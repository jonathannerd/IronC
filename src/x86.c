#include "iron.h"
static void line(char *s, ...) {
    va_list ap;
    va_start(ap, s);
    vfprintf(out, s, ap);
    va_end(ap);
    fputc('\n', out);
}
// Darwin adds an underscore to C symbols. ELF needs a leading dot
// here to keep branch labels distinct from valid identifiers like L1.
static char *local_label(int id) {
    return fmt(darwin ? "L%d" : ".L%d", id);
}
static char *mangle(Symbol *s) {
    char *name = darwin ? fmt("_%s", s->name) : s->name;
    for (char *p = name; *p; p++)
        if ((unsigned char)*p >= 128)
            return fmt("\"%s\"", name);
    return name;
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
enum { NO_CLASS, INTEGER_CLASS, SSE_CLASS, X87_CLASS, X87_UP, COMPLEX_X87, MEMORY_CLASS };
static int merge_class(int a, int b) {
    if (!a || a == b)
        return b;
    if (a == MEMORY_CLASS || b == MEMORY_CLASS)
        return MEMORY_CLASS;
    if (a == INTEGER_CLASS || b == INTEGER_CLASS)
        return INTEGER_CLASS;
    // A union mixing floating register classes must reside in memory.
    return MEMORY_CLASS;
}
static void classify(Type *t, int off, int *cls) {
    if (t->kind == RECORD) {
        for (Field *f = t->fields; f; f = f->next)
            classify(f->type, off + f->offset, cls);
    } else if (t->kind == ARRAY) {
        for (int i = 0; i < t->len; i++)
            classify(t->base, off + i * t->base->size, cls);
    } else if (extended(t)) {
        cls[0] = merge_class(cls[0], X87_CLASS);
        cls[1] = merge_class(cls[1], X87_UP);
    } else {
        int kind = t->kind == REAL ? SSE_CLASS : INTEGER_CLASS;
        cls[off / 8] = merge_class(cls[off / 8], kind);
    }
}
// The x87 pair travels on the stack for parameters and in ST(0) for
// returns. Darwin assigns an orphaned X87UP eightbyte to an SSE register.
static int abi_class(Type *t, int *cls) {
    if (t->size > 16)
        return MEMORY_CLASS;
    classify(t, 0, cls);
    if (cls[0] == MEMORY_CLASS || cls[1] == MEMORY_CLASS)
        return MEMORY_CLASS;
    if (cls[0] == X87_CLASS)
        return X87_CLASS;
    if (cls[1] == X87_UP) {
        if (!darwin)
            return MEMORY_CLASS;
        cls[1] = SSE_CLASS;
    }
    return NO_CLASS;
}
static int return_class(Type *t) {
    // Only the bare complex type gets two x87 return registers. Its
    // parameters and even single-member wrappers still travel in memory.
    if (t->is_complex && extended(t->base))
        return COMPLEX_X87;
    int cls[2] = {0};
    return abi_class(t, cls);
}
int indirect_return(Type *t) {
    return t->kind == RECORD && return_class(t) == MEMORY_CLASS;
}
static Place *place(Abi *a, Type *t) {
    Place *p = alloc(sizeof(Place));
    p->count = (t->size + 7) / 8;
    int g = a->gp, f = a->fp;
    int memory = abi_class(t, p->cls);
    if (!memory) {
        for (int i = 0; i < p->count; i++)
            p->index[i] = p->cls[i] == SSE_CLASS ? f++ : g++;
    }
    if (memory || g > 6 || f > 8) {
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
    if (p->cls[k] == SSE_CLASS)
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
            line("  mov %s, -%d(%%rbp)",
                 reg(s->type->kind == RECORD || extended(s->type) ? 8 : s->type->size),
                 s->offset - 8 * k);
        }
    }
    f->ngp = a.gp;
    f->nfp = a.fp;
    f->nstack = a.stack;
}
static char *home(int v);
// The IR value is a pointer to an immutable, aligned 80-bit snapshot.
// Pop ST(0) immediately so nested calls always start with an empty stack.
static void save_extended(Inst *i) {
    if (!i->result)
        fail("missing extended temporary");
    line("  fstpt -%d(%%rbp)", i->result);
    line("  leaq -%d(%%rbp), %%rax", i->result);
}
static void call(Inst *i) {
    Abi a = {0};
    if (indirect_return(i->type)) {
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
        int rec = i->types[j]->kind == RECORD || extended(i->types[j]);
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
    if (return_class(i->type) == COMPLEX_X87) {
        line("  fstpt -%d(%%rbp)", i->result);
        line("  fstpt -%d(%%rbp)", i->result - 16);
        line("  leaq -%d(%%rbp), %%rax", i->result);
        return;
    }
    if (return_class(i->type) == X87_CLASS) {
        save_extended(i);
        return;
    }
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
    if (return_class(i->type) == COMPLEX_X87 && i->x) {
        line("  fldt 16(%%rax)");
        line("  fldt (%%rax)");
    } else if (return_class(i->type) == X87_CLASS && i->x)
        line("  fldt (%%rax)");
    else if (i->type->kind == REAL)
        line("  movq %%rax, %%xmm0");
    else if (i->type->kind == RECORD && i->x) {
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
static void real_flags(int op) {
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
}
static void extended_truth(void) {
    line("  movzwq 8(%%rax), %%rcx");
    line("  andl $32767, %%ecx");
    line("  movq (%%rax), %%rax");
    line("  orq %%rcx, %%rax");
}
static void extended_cast(Inst *i) {
    if (extended(i->from) && extended(i->type))
        return;
    if (extended(i->type)) {
        line("  subq $16, %%rsp");
        line("  movq %%rax, (%%rsp)");
        if (i->from->kind == REAL)
            line(i->from->size == 4 ? "  flds (%%rsp)" : "  fldl (%%rsp)");
        else {
            line("  fildll (%%rsp)");
            if (i->from->uns && i->from->size == 8) {
                // Every uint64_t is exactly representable. For negative
                // signed bit patterns add 2^64 after the signed conversion.
                int done = label();
                line("  testq %%rax, %%rax");
                line("  jns %s", local_label(done));
                line("  movabsq $%ld, %%rax", 0x43f0000000000000L);
                line("  movq %%rax, (%%rsp)");
                line("  faddl (%%rsp)");
                line("%s:", local_label(done));
            }
        }
        line("  addq $16, %%rsp");
        save_extended(i);
    } else if (i->type->kind == REAL) {
        line("  subq $16, %%rsp");
        line("  fldt (%%rax)");
        line(i->type->size == 4 ? "  fstps (%%rsp)" : "  fstpl (%%rsp)");
        line(i->type->size == 4 ? "  movl (%%rsp), %%eax" : "  movq (%%rsp), %%rax");
        line("  addq $16, %%rsp");
    } else if (i->type->boolean)
        extended_truth();
    else {
        // Truncate the explicit significand directly. This handles the
        // unsigned upper half without changing the x87 rounding control.
        int zero = label(), done = label();
        line("  movzwq 8(%%rax), %%rdx");
        line("  movq (%%rax), %%rax");
        line("  movl %%edx, %%edi");
        line("  andl $32767, %%edi");
        line("  cmpl $16383, %%edi");
        line("  jb %s", local_label(zero));
        line("  movl $16446, %%ecx");
        line("  subl %%edi, %%ecx");
        line("  shrq %%cl, %%rax");
        line("  cmpl $32768, %%edx");
        line("  jb %s", local_label(done));
        line("  xorq %%rcx, %%rcx");
        line("  subq %%rax, %%rcx");
        line("  movq %%rcx, %%rax");
        line("  jmp %s", local_label(done));
        line("%s:", local_label(zero));
        line("  xorl %%eax, %%eax");
        line("%s:", local_label(done));
    }
}
static void extended_op(Inst *i) {
    int op = i->op;
    if (op == CAST) {
        extended_cast(i);
        return;
    }
    if (op == NUM) {
        line("  movabsq $%ld, %%rax", i->val);
        line("  movq %%rax, -%d(%%rbp)", i->result);
        line("  movq $%d, -%d(%%rbp)", i->exponent, i->result - 8);
        line("  leaq -%d(%%rbp), %%rax", i->result);
        return;
    }
    if (op == DIV_SCALE) {
        // E is the larger biased exponent. The scale factor has explicit
        // integer bit 1 and exponent max(1, 2*bias - E), including E=0.
        int have_max = label(), normal = label();
        line("  movzwq 8(%%rax), %%rdx");
        line("  movzwq 8(%%rcx), %%rcx");
        line("  andl $32767, %%edx");
        line("  andl $32767, %%ecx");
        line("  cmpl %%ecx, %%edx");
        line("  jae %s", local_label(have_max));
        line("  movl %%ecx, %%edx");
        line("%s:", local_label(have_max));
        line("  movl $32766, %%eax");
        line("  subl %%edx, %%eax");
        line("  cmpl $1, %%eax");
        line("  jge %s", local_label(normal));
        line("  movl $1, %%eax");
        line("%s:", local_label(normal));
        line("  movq %%rax, -%d(%%rbp)", i->result - 8);
        line("  movabsq $%ld, %%rax", (long)(1UL << 63));
        line("  movq %%rax, -%d(%%rbp)", i->result);
        line("  leaq -%d(%%rbp), %%rax", i->result);
        return;
    }
    if (op == LOAD || op == FNEG) {
        line("  fldt (%%rax)");
        if (op == FNEG)
            line("  fchs");
    } else {
        // Load the right operand first. AT&T fsubp and fdivp then compute
        // ST(0) op ST(1), and comparisons test left against right.
        line("  fldt (%%rcx)");
        line("  fldt (%%rax)");
        if (op == '+')
            line("  faddp");
        else if (op == '-')
            line("  fsubp");
        else if (op == '*')
            line("  fmulp");
        else if (op == '/')
            line("  fdivp");
        else {
            line("  fucomip %%st(1), %%st");
            line("  fstp %%st(0)");
            real_flags(op);
            return;
        }
    }
    save_extended(i);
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
                line("  jns %s", local_label(small));
                line("  movq %%rax, %%rcx");
                line("  andl $1, %%ecx");
                line("  shrq $1, %%rax");
                line("  orq %%rcx, %%rax");
                line("  cvtsi2%sq %%rax, %%xmm0", d);
                line("  add%s %%xmm0, %%xmm0", d);
                line("  jmp %s", local_label(done));
                line("%s:", local_label(small));
                line("  cvtsi2%sq %%rax, %%xmm0", d);
                line("%s:", local_label(done));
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
                line("  jb %s", local_label(small));
                line("  sub%s %%xmm1, %%xmm0", s);
                line("  cvtt%s2siq %%xmm0, %%rax", s);
                line("  btsq $63, %%rax");
                line("  jmp %s", local_label(done));
                line("%s:", local_label(small));
                line("  cvtt%s2siq %%xmm0, %%rax", s);
                line("%s:", local_label(done));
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
            real_flags(op);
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
            line("  ja %s", local_label(stack));
        }
        if (a.fp) {
            line("  cmpl $%d, 4(%%rax)", 176 - 16 * a.fp);
            line("  ja %s", local_label(stack));
        }
        for (int k = 0; k < p->count; k++) {
            int fp = p->cls[k] == SSE_CLASS;
            int offset = fp ? 4 : 0;
            line("  movl %d(%%rax), %%ecx", offset);
            line("  addq 16(%%rax), %%rcx");
            line("  movq (%%rcx), %%rdx");
            line("  movq %%rdx, -%d(%%rbp)", i->result - k * 8);
            line("  addl $%d, %d(%%rax)", fp ? 16 : 8, offset);
        }
        line("  leaq -%d(%%rbp), %%rax", i->result);
        line("  jmp %s", local_label(done));
    }
    line("%s:", local_label(stack));
    line("  movq 8(%%rax), %%rcx");
    if (i->type->align > 8) {
        line("  addq $15, %%rcx");
        line("  andq $-16, %%rcx");
    }
    line("  leaq %d(%%rcx), %%rdx", p->count * 8);
    line("  movq %%rdx, 8(%%rax)");
    line("  movq %%rcx, %%rax");
    line("%s:", local_label(done));
}
static void va_arg_code(Type *t) {
    int stack = label(), done = label();
    int fp = t->kind == REAL;
    int offset = fp ? 4 : 0;
    line("  movl %d(%%rax), %%ecx", offset);
    line("  cmpl $%d, %%ecx", fp ? 176 : 48);
    line("  jae %s", local_label(stack));
    line("  addq 16(%%rax), %%rcx");
    line("  addl $%d, %d(%%rax)", fp ? 16 : 8, offset);
    line("  jmp %s", local_label(done));
    line("%s:", local_label(stack));
    line("  movq 8(%%rax), %%rcx");
    line("  addq $8, 8(%%rax)");
    line("%s:", local_label(done));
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
// Atomic transfers use the low portion of RCX or RDX. The full old
// value is extended according to the object's signedness after the RMW.
static void atomic_instruction(char *op, int size, int use_d, char *address) {
    char suffix = size == 1 ? 'b' : size == 2 ? 'w' : size == 4 ? 'l' : 'q';
    char *c = size == 1 ? "%cl" : size == 2 ? "%cx" : size == 4 ? "%ecx" : "%rcx";
    char *d = size == 1 ? "%dl" : size == 2 ? "%dx" : size == 4 ? "%edx" : "%rdx";
    line("  %s%c %s, (%s)", op, suffix, use_d ? d : c, address);
}
// CMPXCHG16B compares RDX:RAX and replaces it with RCX:RBX on success.
// On failure the observation is already in RDX:RAX for the next attempt.
static void atomic_pair(Inst *i) {
    int op = i->op, retry = label();
    line("  pushq %%rbx");
    line("  movq %%rax, %%rdi");
    if (op == LOAD) {
        // Match zero and write back zero, or read the nonzero pair on failure.
        line("  xorl %%ebx, %%ebx");
        line("  xorl %%ecx, %%ecx");
    } else {
        line("  movq (%%rcx), %%rbx");
        line("  movq 8(%%rcx), %%rcx");
    }
    if (op == COMPARE) {
        line("  movq %s, %%rsi", home(i->args[0]));
        line("  movq (%%rsi), %%rax");
        line("  movq 8(%%rsi), %%rdx");
    } else {
        line("  xorl %%eax, %%eax");
        line("  xorl %%edx, %%edx");
    }
    if (op == EXCHANGE || op == STORE)
        line("%s:", local_label(retry));
    line("  lock cmpxchg16b (%%rdi)");
    if (op == EXCHANGE || op == STORE)
        line("  jne %s", local_label(retry));
    line("  popq %%rbx");
    if (op == STORE)
        return;
    if (op == COMPARE) {
        // POP and MOV preserve the success flag.
        line("  je %s", local_label(retry));
        line("  movq %%rax, (%%rsi)");
        line("  movq %%rdx, 8(%%rsi)");
        line("%s:", local_label(retry));
        line("  sete %%al");
        line("  movzbq %%al, %%rax");
    } else {
        line("  movq %%rax, -%d(%%rbp)", i->result);
        line("  movq %%rdx, -%d(%%rbp)", i->result - 8);
        line("  leaq -%d(%%rbp), %%rax", i->result);
    }
    line("  movq %%rax, %s", home(i->dst));
}
static char *comparison(int op, int uns, int inverse) {
    if (op == EQ || op == NE)
        return ((op == EQ) != inverse) ? "e" : "ne";
    if (op == '<' || op == GE)
        return ((op == '<') != inverse) ? (uns ? "b" : "l") : (uns ? "ae" : "ge");
    if (op == '>' || op == LE)
        return ((op == '>') != inverse) ? (uns ? "a" : "g") : (uns ? "be" : "le");
    return NULL;
}
static int falls_through(Inst *i, int target) {
    return opt && i->next && i->next->op == LABEL && i->next->yes == target;
}
static void branch_flags(Inst *br, int op, int uns) {
    if (falls_through(br, br->yes)) {
        if (br->yes != br->no)
            line("  j%s %s", comparison(op, uns, 1), local_label(br->no));
        return;
    }
    line("  j%s %s", comparison(op, uns, 0), local_label(br->yes));
    if (!falls_through(br, br->no))
        line("  jmp %s", local_label(br->no));
}
// Use the CPU flags directly when the comparison feeds only the next
// branch. Include an adjacent literal only if CMP's sign extension will
// reproduce its complete target representation.
static Inst *compare_branch(Inst *first, int *uses) {
    int immediate = first->op == NUM;
    Inst *i = immediate ? first->next : first;
    if (!i || !i->dst || !i->next || i->next->op != BR || i->next->x != i->dst ||
        uses[i->dst / 8] != 1 || !i->from || i->from->kind == REAL ||
        !comparison(i->op, i->from->uns, 0))
        return NULL;
    long literal = 0;
    if (immediate) {
        if (first->dst != i->y || uses[first->dst / 8] != 1 || first->type->kind != INT)
            return NULL;
        literal = normalize(first->type, first->val);
        if (literal < -2147483647L - 1 || literal > 2147483647L)
            return NULL;
    }
    line("  movq %s, %%rax", home(i->x));
    if (immediate)
        line("  cmpq $%ld, %%rax", literal);
    else
        line("  cmpq %s, %%rax", home(i->y));
    branch_flags(i->next, i->op, i->from->uns);
    return i->next;
}
// Consume only single-use intermediates adjacent to their users. No
// object access can move across a store, a call or a control-flow edge.
static Inst *scalar_read(Inst *address, int *uses) {
    Inst *read = address->next;
    if (!read || read->op != LOAD || read->x != address->dst || uses[address->dst / 8] != 1)
        return NULL;
    Type *t = read->type;
    return !t->atomic && t->kind != RECORD && t->size <= 8 ? read : NULL;
}
static char *address_register(int slot, char *scratch) {
    char *src = home(slot);
    if (*src == '%')
        return src;
    line("  movq %s, %s", src, scratch);
    return scratch;
}
static Inst *address_mode(Inst *first, int *uses) {
    Inst *last;
    char *address;
    if (first->op == ADDR && first->sym->local) {
        last = scalar_read(first, uses);
        if (!last)
            return NULL;
        address = fmt("-%d(%%rbp)", first->sym->offset);
    } else {
        Inst *add = first;
        int scale = 1, index = 0;
        if (first->op == NUM && first->type->kind == INT) {
            Inst *shift = first->next;
            if (!shift || shift->op != SHL || shift->y != first->dst || uses[first->dst / 8] != 1 ||
                shift->type->size != 8 || uses[shift->dst / 8] != 1)
                return NULL;
            long bits = normalize(first->type, first->val);
            add = shift->next;
            if (bits < 1 || bits > 3 || !add || add->y != shift->dst)
                return NULL;
            index = shift->x;
            scale = 1 << bits;
        }
        if (add->op != '+' || add->type->size != 8 ||
            (add->type->kind != PTR && add->type->kind != INT))
            return NULL;
        last = scalar_read(add, uses);
        if (!last && !index)
            return NULL;
        char *base = address_register(add->x, "%rax");
        char *offset = address_register(index ? index : add->y, "%rcx");
        address = fmt("(%s,%s,%d)", base, offset, scale);
        if (!last) {
            line("  leaq %s, %%rax", address);
            line("  movq %%rax, %s", home(add->dst));
            return add;
        }
    }
    line("  mov %s, %s", address, reg(last->type->size));
    if (last->type->boolean)
        line("  movzbq %%al, %%rax");
    widen(last->type);
    line("  movq %%rax, %s", home(last->dst));
    return last;
}
// The dividend is sign-extended in rax. For d = 2^k the bias is
// d-1 for negative inputs and zero otherwise. Subtract it again after
// masking for the C remainder, whose sign follows the dividend.
static void signed_division(Inst *i) {
    unsigned long d = i->val < 0 ? 0UL - (unsigned long)i->val : (unsigned long)i->val;
    int k = 0;
    for (unsigned long bits = d; bits > 1; bits >>= 1)
        k++;
    if (k) {
        line("  cqto");
        line("  shrq $%d, %%rdx", 64 - k);
        line("  addq %%rdx, %%rax");
        if (i->op == SDIV_POW2)
            line("  sarq $%d, %%rax", k);
        else {
            if (k <= 31)
                line("  andq $%ld, %%rax", (long)(d - 1));
            else {
                // A 64-bit AND sign-extends its 32-bit immediate.
                line("  shlq $%d, %%rax", 64 - k);
                line("  shrq $%d, %%rax", 64 - k);
            }
            line("  subq %%rdx, %%rax");
        }
    }
    if (i->op == SDIV_POW2 && i->val < 0)
        line("  negq %%rax");
}
// A terminal, single-use integer is already in the return register.
static Inst *integer_result(Inst *i, int *uses) {
    if (i->next && i->next->op == RET && i->next->x == i->dst && uses[i->dst / 8] == 1) {
        result_code(i->next, current);
        return i->next;
    }
    line("  movq %%rax, %s", home(i->dst));
    return i;
}
// Select an integer source directly from its assigned register or
// frame home. No C load is moved. A single-use, adjacent literal can
// disappear only when the encoding reproduces its normalized value.
static Inst *integer_source(Inst *first, int *uses) {
    int literal = first->op == NUM;
    Inst *i = literal ? first->next : first;
    if (!i || !i->x || !i->y || !i->dst || !i->from ||
        (i->from->kind != INT && i->from->kind != PTR) ||
        (i->type->kind != INT && i->type->kind != PTR))
        return NULL;
    int op = i->op;
    int shift = op == SHL || op == SHR;
    char *code = op == '+'   ? "add"
                 : op == '-' ? "sub"
                 : op == '*' ? "imul"
                 : op == '&' ? "and"
                 : op == '|' ? "or"
                 : op == '^' ? "xor"
                 : op == SHL ? "shl"
                 : op == SHR ? (i->from->uns ? "shr" : "sar")
                             : NULL;
    if (!code || (shift && !literal))
        return NULL;
    char *source;
    if (literal) {
        if (first->type->kind != INT || first->dst != i->y || uses[i->y / 8] != 1)
            return NULL;
        long v = normalize(first->type, first->val);
        if (shift ? (v < 0 || v >= 8 * i->type->size) : (v < -2147483648L || v > 2147483647L))
            return NULL;
        source = fmt("$%ld", v);
    } else
        source = home(i->y);
    line("  movq %s, %%rax", home(i->x));
    line("  %sq %s, %%rax", code, source);
    widen(i->type);
    return integer_result(i, uses);
}
static Inst *integer_literal(Inst *i, int *uses) {
    if (i->op != NUM || i->type->kind != INT)
        return NULL;
    long n = normalize(i->type, i->val);
    if (!n)
        line("  xorl %%eax, %%eax");
    else if ((unsigned long)n <= 4294967295UL)
        line("  movl $%ld, %%eax", n);
    else if (n >= -2147483648L && n < 0)
        line("  movq $%ld, %%rax", n);
    else
        line("  movabsq $%ld, %%rax", n);
    return integer_result(i, uses);
}
static void instruction(Inst *i) {
    int op = i->op;
    if (op == LABEL) {
        line("%s:", local_label(i->yes));
        return;
    }
    if (op == TRAP) {
        line("  ud2");
        return;
    }
    if (op == JUMP) {
        if (!falls_through(i, i->yes))
            line("  jmp %s", local_label(i->yes));
        return;
    }
    if (i->x && op != CALL)
        line("  movq %s, %%rax", home(i->x));
    if (i->y)
        line("  movq %s, %%rcx", home(i->y));
    if (wide_atomic(i)) {
        atomic_pair(i);
        return;
    }
    if (op == BR) {
        if (extended(i->type))
            extended_truth();
        else if (i->type->kind == REAL)
            line(i->type->size == 4 ? "  shll $1, %%eax" : "  shlq $1, %%rax");
        line("  testq %%rax, %%rax");
        branch_flags(i, NE, 0);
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
    if (op == STORE && extended(i->type)) {
        line("  fldt (%%rcx)");
        line("  fstpt (%%rax)");
        return;
    }
    if (op == VAARG && (i->type->kind == RECORD || extended(i->type)))
        va_record(i);
    else if (op == VAARG)
        va_arg_code(i->type);
    else if (op != MOVE && op != CALL && op != ZERO && (extended(i->type) || extended(i->from)))
        extended_op(i);
    else if (op == NUM)
        line("  movabsq $%ld, %%rax", i->val);
    else if (op == ADDR) {
        Symbol *s = i->sym;
        if (s->local)
            line("  leaq -%d(%%rbp), %%rax", s->offset);
        else if (s->tls) {
            line("  movq %%fs:0, %%rax");
            line("  leaq %s@TPOFF(%%rax), %%rax", mangle(s));
        } else if (s->internal || s->defined)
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
    } else if (op == FENCE) {
        line("  mfence");
        return;
    } else if (op == STORE && i->type->atomic) {
        atomic_instruction("xchg", i->type->size, 0, "%rax");
        return;
    } else if (op == FETCH || op == EXCHANGE) {
        atomic_instruction(op == FETCH ? "lock xadd" : "xchg", i->type->size, 0, "%rax");
        line("  movq %%rcx, %%rax");
    } else if (op == FETCH_AND || op == FETCH_OR || op == FETCH_XOR) {
        // A failed cmpxchg reloads the observed value into the accumulator.
        // Recompute the desired bits, without reevaluating the C operands.
        int retry = label();
        line("  movq %%rax, %%rdi");
        line("  mov (%%rdi), %s", reg(i->type->size));
        line("%s:", local_label(retry));
        line("  movq %%rax, %%rdx");
        line("  %sq %%rcx, %%rdx", op == FETCH_AND ? "and" : op == FETCH_OR ? "or" : "xor");
        atomic_instruction("lock cmpxchg", i->type->size, 1, "%rdi");
        line("  jne %s", local_label(retry));
    } else if (op == COMPARE) {
        int done = label();
        line("  movq %%rax, %%rdi");
        line("  movq %s, %%rdx", home(i->args[0]));
        line("  mov (%%rdx), %s", reg(i->from->size));
        atomic_instruction("lock cmpxchg", i->from->size, 0, "%rdi");
        line("  je %s", local_label(done));
        line("  mov %s, (%%rdx)", reg(i->from->size));
        line("%s:", local_label(done));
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
    else if (op == SDIV_POW2 || op == SREM_POW2)
        signed_division(i);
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
        char *cc = comparison(op, u, 0);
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
static int zero_data(Symbol *s) {
    if (!s->bytes)
        return 1;
    if (s->relocs)
        return 0;
    for (int j = 0; j < s->type->size; j++)
        if (s->bytes[j])
            return 0;
    return 1;
}
// Emit each byte and relocation once. Coalesce holes in sparse tables
// instead of expanding every zero into a separate assembly directive.
static void data_bytes(char *bytes, int begin, int end) {
    while (begin < end) {
        if (!bytes[begin]) {
            int start = begin++;
            while (begin < end && !bytes[begin])
                begin++;
            line("  .zero %d", begin - start);
        } else {
            fprintf(out, "  .byte %d", (unsigned char)bytes[begin++]);
            for (int n = 1; n < 16 && begin < end && bytes[begin]; n++)
                fprintf(out, ",%d", (unsigned char)bytes[begin++]);
            fputc('\n', out);
        }
    }
}
void assembly(Function *f) {
    enum { REGULAR, THREAD, THREAD_ZERO, ZERO_FILL, LITERAL };
    int section = REGULAR;
    line(".data");
    for (Symbol *s = globals; s; s = s->next) {
        if (!s->defined || s->type->kind == FUNC)
            continue;
        // Only tentative, externally linked non-TLS objects are common.
        // An explicit initializer, including =0, remains a definition.
        if (common_symbols && !s->internal && !s->tls && !s->bytes) {
            line(".comm %s,%d,%d", mangle(s), s->type->size, s->type->align);
            continue;
        }
        int zero = zero_data(s);
        int target = s->tls ? (zero ? THREAD_ZERO : THREAD) : zero && !darwin ? ZERO_FILL : REGULAR;
        if (s->literal_storage)
            target = LITERAL;
        if (section != target) {
            section = target;
            line(section == THREAD        ? ".section .tdata,\"awT\",@progbits"
                 : section == THREAD_ZERO ? ".section .tbss,\"awT\",@nobits"
                 : section == ZERO_FILL   ? ".bss"
                 : section == LITERAL ? (darwin ? ".section __TEXT,__const" : ".section .rodata")
                                      : ".data");
        }
        if (!s->internal)
            line(".globl %s", mangle(s));
        line(".balign %d", s->type->align);
        line("%s:", mangle(s));
        if (zero) {
            line("  .zero %d", s->type->size);
            continue;
        }
        int start = 0;
        for (Reloc *r = s->relocs; r; r = r->next) {
            data_bytes(s->bytes, start, r->offset);
            line("  .quad %s%+ld", mangle(r->sym), r->addend);
            start = r->offset + 8;
        }
        data_bytes(s->bytes, start, s->type->size);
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
        ArenaMark scratch;
        mark_arena(&scratch);
        int *uses = opt ? operand_uses(f) : NULL;
        for (Inst *i = f->first; i; i = i->next) {
            Inst *last = opt ? compare_branch(i, uses) : NULL;
            if (opt && !last)
                last = address_mode(i, uses);
            if (opt && !last)
                last = integer_source(i, uses);
            if (opt && !last)
                last = integer_literal(i, uses);
            if (last)
                i = last;
            else
                instruction(i);
        }
        rewind_arena(&scratch);
    }
    if (!darwin)
        line(".section .note.GNU-stack,\"\",@progbits");
}
