#include "iron.h"

static Function *fun;
int wide_atomic(Inst *i) {
    int op = i->op;
    if (op != LOAD && op != STORE && op != COMPARE && op != EXCHANGE)
        return 0;
    Type *t = op == COMPARE || op == EXCHANGE ? i->from : i->type;
    return t && t->atomic && t->kind == RECORD && t->size == 16;
}
static Inst *emit(int op, Type *t, int x, int y) {
    Inst *i = alloc(sizeof(Inst));
    i->op = op;
    i->type = t;
    i->x = x;
    i->y = y;
    if (fun->last)
        fun->last->next = i;
    else
        fun->first = i;
    fun->last = i;
    return i;
}
static Inst *value(int op, Type *t, int x, int y) {
    Inst *i = emit(op, t, x, y);
    i->dst = slot(fun, 8, 8);
    if (extended(t))
        i->result = object_home(fun, t);
    return i;
}
static int lower_node(Node *n);
static int addr(Node *n) {
    if (n->op == LITERAL) {
        lower_node(n->a);
        return addr(n->b);
    }
    if (n->op == DEREF)
        return lower_node(n->a);
    if (n->type->kind == RECORD && n->op != VAR)
        return lower_node(n);
    if (n->op != VAR)
        error(n->at, "not addressable");
    Type *address = ptr(n->type);
    Inst *i = value(ADDR, n->type->bound ? ptr(address) : address, 0, 0);
    i->sym = n->sym;
    if (n->type->bound)
        return value(LOAD, address, i->dst, 0)->dst;
    return i->dst;
}
static int ended(void) {
    Inst *i = fun->last;
    return i && (i->op == JUMP || i->op == BR || i->op == RET || i->op == TRAP);
}
static void jump(int dest) {
    if (!ended())
        emit(JUMP, tvoid, 0, 0)->yes = dest;
}
static void mark(int id) {
    if (fun->last)
        jump(id);
    emit(LABEL, tvoid, 0, 0)->yes = id;
}
static void condition(Node *n, int yes, int no) {
    if (!n) {
        jump(yes);
        return;
    }
    if (n->op == LAND || n->op == LOR) {
        int mid = label();
        if (n->op == LAND)
            condition(n->a, mid, no);
        else
            condition(n->a, yes, mid);
        mark(mid);
        condition(n->b, yes, no);
        return;
    }
    int x = lower_node(n);
    Inst *i = emit(BR, n->type, x, 0);
    i->yes = yes;
    i->no = no;
}
static int constant(Type *t, long val) {
    Inst *i = value(NUM, t, 0, 0);
    i->val = val;
    return i->dst;
}
static int word_op(int op, int a, int b, Type *t) {
    Inst *i = value(op, t, a, b);
    i->from = t;
    return i->dst;
}
// Move the field sign bit into bit 63, then extend while shifting back.
static int extract_bits(Type *t, int raw, int shift) {
    int left = constant(tint, 64 - shift - t->bits);
    int right = constant(tint, 64 - t->bits);
    int high = word_op(SHL, raw, left, tulong);
    int bits = word_op(SHR, high, right, t->uns ? tulong : tlong);
    return value(MOVE, t, bits, 0)->dst;
}
static Type *storage(Type *t) {
    if (!t->bits)
        return t;
    Type *word = alloc(sizeof(Type));
    *word = *t;
    word->boolean = 0;
    word->bits = 0;
    word->shift = 0;
    return word;
}
static int store_bits(Type *t, int addr_id, int val) {
    unsigned long mask = field_mask(t);
    int raw = value(LOAD, storage(t), addr_id, 0)->dst;
    int keep = word_op('&', raw, constant(tulong, ~mask), tulong);
    int put = word_op(SHL, val, constant(tint, t->shift), tulong);
    put = word_op('&', put, constant(tulong, mask), tulong);
    int merged = word_op('|', keep, put, tulong);
    emit(STORE, storage(t), addr_id, merged);
    return extract_bits(t, val, 0);
}
// Reserve the unoptimized layout as usual, but pack addressable record
// storage together in the optimized layout before assigning spill homes.
int object_home(Function *fun, Type *t) {
    int size = align_up(t->size, 8);
    int align = t->align > 8 ? t->align : 8;
    int offset = slot(fun, size, align);
    if (!opt)
        return offset;
    fun->frame = align_up(fun->frame + size, align);
    return fun->frame;
}
// Capture a by-value aggregate at its evaluation point, including a
// padded final eightbyte so register moves never read past a C object.
static int temporary(Type *t) {
    Symbol *s = alloc(sizeof(Symbol));
    s->type = t;
    s->name = "aggregate.tmp";
    s->local = 1;
    s->offset = object_home(fun, t);
    Inst *p = value(ADDR, ptr(t), 0, 0);
    p->sym = s;
    return p->dst;
}
static int snapshot(Type *t, int src) {
    if (t->atomic)
        t = t->origin;
    int home = temporary(t);
    emit(STORE, t, home, src);
    return home;
}
// Only the transfer to or from the shared object is atomic. Keep record
// values addressable for field selection, calls and returns. Move exactly
// the representation width, even if the temporary has a padded stack home.
static Type *record_word(Type *t, int shared) {
    Type *w = alloc(sizeof(Type));
    w->kind = INT;
    w->size = t->size;
    w->align = shared ? t->size : t->origin->align;
    w->uns = 1;
    w->atomic = shared;
    return w;
}
static int materialize_record(Type *t, int bits) {
    int home = temporary(t->origin);
    emit(STORE, record_word(t, 0), home, bits);
    return home;
}
static int imag_addr(int home, Type *t) {
    return word_op('+', home, constant(tlong, t->base->size), ptr(t->base));
}
static Node *reference(Type *t, int id) {
    Node *x = alloc(sizeof(Node));
    x->op = IR_REF;
    x->type = t;
    x->val = id;
    return x;
}
static Parts split_value(Type *t, int id) {
    Parts p = {0};
    if (!t)
        return p;
    if (!t->is_complex) {
        p.re = reference(t, id);
        return p;
    }
    p.re = reference(t->base, value(LOAD, t->base, id, 0)->dst);
    p.im = reference(t->base, value(LOAD, t->base, imag_addr(id, t), 0)->dst);
    return p;
}
static int complex_op(Token *at, int op, Type *t, Type *left, int x, Type *right, int y) {
    Parts a = split_value(left, x), b = split_value(right, y);
    Parts z = components(at, op, t, a, b);
    int re = lower_node(z.re);
    if (!z.im)
        return re;
    int im = lower_node(z.im);
    int home = temporary(t);
    emit(STORE, t->base, home, re);
    emit(STORE, t->base, imag_addr(home, t), im);
    return home;
}

static int updated_value(Node *n, int old, int b) {
    Type *t = n->type;
    if (n->arithmetic->is_complex) {
        Type *u = n->arithmetic, *lhs = t->is_complex ? u : u->base;
        int x = old;
        if (t != lhs)
            x = complex_op(n->at, CAST, lhs, t, x, NULL, 0);
        b = complex_op(n->at, n->val, u, lhs, x, n->b->type, b);
        if (t != u)
            b = complex_op(n->at, CAST, t, u, b, NULL, 0);
    } else {
        Type *u = n->arithmetic;
        int lhs = old;
        if (t != u) {
            Inst *extend = value(CAST, u, old, 0);
            extend->from = t;
            lhs = extend->dst;
        }
        Inst *calc = value(n->val, u, lhs, b);
        calc->from = u;
        b = calc->dst;
        if (t != u) {
            Inst *convert = value(CAST, t, b, 0);
            convert->from = u;
            b = convert->dst;
        }
    }
    return b;
}
static void comparison_pointer(Inst *i, int address, Type *type) {
    i->argc = 1;
    i->args = alloc(sizeof(int));
    i->args[0] = address;
    i->types = alloc(sizeof(Type *));
    i->types[0] = type;
}
// Compound operations without a single machine instruction retry on
// contention. The address and RHS dominate the backedge. A failed CMPXCHG
// replaces the private expected value, including the exact bits of a NaN.
static int atomic_update(Node *n) {
    Type *t = n->type;
    Type *plain = alloc(sizeof(Type));
    *plain = *t;
    plain->vol = plain->atomic = 0;
    int a = addr(n->a);
    int b = lower_node(n->b);
    // A complex operand is represented by an address during arithmetic.
    // A single compare-exchange transfers both components as one value.
    int packed = t->is_complex && t->size == 8;
    Type *access = packed ? record_word(t, 1) : t;
    Type *local = packed ? record_word(t, 0) : plain;
    int expected = temporary(plain);
    Inst *initial = value(LOAD, access, a, 0);
    if (wide_atomic(initial))
        initial->result = object_home(fun, t);
    emit(STORE, local, expected, initial->dst);
    int again = label(), done = label();
    mark(again);
    int old = t->is_complex ? expected : value(LOAD, plain, expected, 0)->dst;
    int desired = updated_value(n, old, b);
    int bits = packed ? value(LOAD, local, desired, 0)->dst : desired;
    Inst *attempt = value(COMPARE, tint, a, bits);
    attempt->from = access;
    comparison_pointer(attempt, expected, ptr(plain));
    Inst *branch = emit(BR, tint, attempt->dst, 0);
    branch->yes = done;
    branch->no = again;
    mark(done);
    return n->post ? old : desired;
}
static void test_case(Type *t, int op, int x, long key, int yes, int no) {
    int y = constant(t, key);
    Inst *cmp = value(op, tint, x, y);
    cmp->from = t;
    Inst *br = emit(BR, tint, cmp->dst, 0);
    br->yes = yes;
    br->no = no;
}
// A dense dispatch has already excluded values outside its interval.
// Every leaf then has a unique destination. Sparse leaves must still
// check equality because the input may fall in a gap between labels.
static void dispatch(Type *t, int x, Node **cases, int n, int miss, int dense) {
    if (!dense && n <= 4) {
        for (int k = 0; k < n; ++k) {
            int next = k + 1 == n ? miss : label();
            test_case(t, EQ, x, cases[k]->val, cases[k]->label, next);
            if (next != miss)
                mark(next);
        }
        return;
    }
    int mid = n / 2;
    int left = dense && mid == 1 ? cases[0]->label : label();
    int right = dense && n - mid == 1 ? cases[mid]->label : label();
    test_case(t, '<', x, cases[mid]->val, left, right);
    if (!dense || mid > 1) {
        mark(left);
        dispatch(t, x, cases, mid, miss, dense);
    }
    if (!dense || n - mid > 1) {
        mark(right);
        dispatch(t, x, cases + mid, n - mid, miss, dense);
    }
}
static void lower_switch(Node *n) {
    int x = lower_node(n->a);
    Type *t = n->a->type;
    int miss = n->label ? n->label : n->end;
    if (!opt || n->val < 8) {
        for (Node *p = n->c; p; p = p->case_next) {
            int next = label();
            test_case(t, EQ, x, p->val, p->label, next);
            mark(next);
        }
        jump(miss);
        return;
    }
    Node **cases = n->cases;
    int count = n->val;
    unsigned long span = (unsigned long)cases[count - 1]->val - (unsigned long)cases[0]->val;
    int dense = span == (unsigned long)count - 1;
    if (dense) {
        // Unsigned subtraction rejects inputs below the low endpoint by
        // wrapping, including when the interval crosses signed zero.
        Type *u = t->size == 8 ? tulong : tuint;
        int low = constant(u, normalize(u, cases[0]->val));
        int offset = word_op('-', x, low, u);
        int inside = label();
        test_case(u, '<', offset, count, inside, miss);
        mark(inside);
    }
    dispatch(t, x, cases, count, miss, dense);
}
static int lower_node(Node *n) {
    if (!n)
        return 0;
    if (ended())
        mark(label());
    Type *t = n->type;
    int op = n->op;
    if (op == IR_REF)
        return n->val;
    if (op == NUM) {
        int id = constant(t, n->val);
        fun->last->exponent = n->exponent;
        return id;
    }
    if (op == ADDR)
        return addr(n->a);
    if (op == VAR || op == DEREF || op == LITERAL) {
        int a = addr(n);
        if (t->atomic && t->kind == RECORD) {
            if (t->size == 16) {
                Inst *i = value(LOAD, t, a, 0);
                i->result = object_home(fun, t);
                return i->dst;
            }
            int bits = value(LOAD, record_word(t, 1), a, 0)->dst;
            return materialize_record(t, bits);
        }
        if (t->is_complex)
            return snapshot(t, a);
        if (t->kind == ARRAY || t->kind == FUNC || t->kind == RECORD)
            return a;
        int raw = value(LOAD, storage(t), a, 0)->dst;
        return t->bits ? extract_bits(t, raw, t->shift) : raw;
    }
    if (op == STACK_ALLOC || op == STACK_RESTORE || op == STACK_MARK) {
        int size = lower_node(n->a);
        emit(op, tvoid, size, 0)->sym = n->sym;
        return 0;
    }
    if (op == ZERO) {
        emit(ZERO, t, addr(n->a), 0);
        return 0;
    }
    if (op == BLOCK) {
        for (Node *p = n->a; p; p = p->next)
            lower_node(p);
        return 0;
    }
    if (op == LABEL) {
        mark(n->label);
        lower_node(n->a);
        return 0;
    }
    if (op == SWITCH) {
        lower_switch(n);
        lower_node(n->b);
        mark(n->end);
        return 0;
    }
    if (op == LOOP) {
        int check = label(), body = label();
        lower_node(n->a);
        jump(n->post ? body : check);
        mark(check);
        condition(n->b, body, n->end);
        mark(body);
        lower_node(n->d);
        mark(n->label);
        lower_node(n->c);
        jump(check);
        mark(n->end);
        if (n->sym)
            emit(STACK_RESTORE, tvoid, 0, 0)->sym = n->sym;
        return 0;
    }
    if (op == JUMP) {
        if (n->sym)
            emit(STACK_RESTORE, tvoid, 0, 0)->sym = n->sym;
        jump(n->label);
        return 0;
    }
    if (op == IF || op == COND || op == LAND || op == LOR) {
        int yes = label(), no = label(), join = label();
        int logic = op == LAND || op == LOR;
        int dst = t->kind == VOID ? 0 : slot(fun, 8, 8);
        condition(logic ? n : n->a, yes, no);
        mark(yes);
        int a = logic ? constant(t, 1) : lower_node(n->b);
        if (dst)
            emit(MOVE, t, a, 0)->dst = dst;
        jump(join);
        mark(no);
        int b = logic ? constant(t, 0) : lower_node(n->c);
        if (dst)
            emit(MOVE, t, b, 0)->dst = dst;
        mark(join);
        return dst;
    }
    // Boolean arithmetic promotes before converting its result to 0 or
    // 1. A byte fetch-add would store 2 for true += 1 and cannot perform
    // the required normalization as part of the same atomic operation.
    if (op == UPDATE && t->atomic &&
        (t->boolean || n->arithmetic->is_complex || n->arithmetic->kind == REAL ||
         (n->val != '+' && n->val != '-' && n->val != '&' && n->val != '|' && n->val != '^')))
        return atomic_update(n);
    if (op == EXCHANGE || op == COMPARE || (op == UPDATE && t->atomic)) {
        int a = addr(n->a);
        int b = lower_node(n->b);
        int expected = lower_node(n->c);
        if (op == UPDATE && n->val == '-')
            b = word_op('-', constant(t, 0), b, t);
        int operation = n->val == '&'   ? FETCH_AND
                        : n->val == '|' ? FETCH_OR
                        : n->val == '^' ? FETCH_XOR
                                        : FETCH;
        Type *object = n->a->type;
        int record = object->kind == RECORD && object->size <= 8;
        if (record)
            b = value(LOAD, record_word(object, 0), b, 0)->dst;
        Type *access = record ? record_word(object, 1) : object;
        Inst *i = value(op == UPDATE ? operation : op, record && op == EXCHANGE ? access : t, a, b);
        i->from = access;
        if (record && op == EXCHANGE)
            return materialize_record(object, i->dst);
        if (op == EXCHANGE && object->kind == RECORD)
            i->result = object_home(fun, object);
        if (op == COMPARE)
            comparison_pointer(i, expected, n->c->type);
        if (op == UPDATE && !n->post)
            return word_op(operation == FETCH ? '+' : n->val, i->dst, b, t);
        return i->dst;
    }
    if (op == '=' || op == UPDATE) {
        int a = addr(n->a), old = 0;
        if (op == UPDATE) {
            old = t->is_complex ? snapshot(t, a) : value(LOAD, storage(t), a, 0)->dst;
            if (t->bits)
                old = extract_bits(t, old, t->shift);
        }
        int b = lower_node(n->b);
        if (op == UPDATE)
            b = updated_value(n, old, b);
        if (t->atomic && t->kind == RECORD && t->size <= 8) {
            int bits = value(LOAD, record_word(t, 0), b, 0)->dst;
            emit(STORE, record_word(t, 1), a, bits);
        } else if (t->bits)
            b = store_bits(t, a, b);
        else
            emit(STORE, t, a, b);
        return n->post ? old : b;
    }
    int x = lower_node(n->a);
    if (op == VASTART || op == FENCE) {
        emit(op, t, x, 0);
        return 0;
    }
    if (op == VAARG) {
        Inst *i = value(op, t, x, 0);
        if (t->kind == RECORD)
            i->result = object_home(fun, t);
        return i->dst;
    }
    if (op == RET && t->kind == RECORD && t->size % 8)
        x = snapshot(t, x);
    if (op == RET) {
        if (fun->sym->no_return)
            emit(TRAP, tvoid, 0, 0);
        else
            emit(RET, t, x, 0);
        return 0;
    }
    if (op == CAST && t->kind == VOID)
        return 0;
    if (op == CALL) {
        int count = 0;
        for (Node *p = n->b; p; p = p->next)
            count++;
        int *args = alloc(count * sizeof(int));
        Type **types = alloc(count * sizeof(Type *));
        int j = 0;
        for (Node *p = n->b; p; p = p->next) {
            types[j] = p->type;
            int arg = lower_node(p);
            if (p->type->kind == RECORD)
                arg = snapshot(p->type, arg);
            args[j++] = arg;
        }
        Inst *call = value(CALL, t, x, 0);
        if (t->kind == RECORD)
            call->result = object_home(fun, t);
        call->from = n->a->type->base;
        call->argc = count;
        call->args = args;
        call->types = types;
        // A direct call to a declared non-returning function has no normal
        // successor. Keep parsing the remaining expression in a fresh block.
        if (n->a->op == ADDR && n->a->a->op == VAR && n->a->a->sym->no_return) {
            emit(TRAP, tvoid, 0, 0);
            mark(label());
        }
        return call->dst;
    }
    int y = lower_node(n->b);
    if (op == ',')
        return y;
    if (t->is_complex || n->a->type->is_complex || (n->b && n->b->type->is_complex))
        return complex_op(n->at, op, t, n->a->type, x, n->b ? n->b->type : NULL, y);
    Inst *i = value(op, t, x, y);
    i->from = n->a->type;
    // This synthetic leaf is shared by both halves of a single quotient.
    if (op == DIV_SCALE) {
        n->op = IR_REF;
        n->val = i->dst;
    }
    return i->dst;
}
void lower(Function *f) {
    for (; f; f = f->next) {
        fun = f;
        if (indirect_return(f->signature->base))
            f->sret = slot(f, 8, 8);
        if (f->signature->variadic)
            f->save = slot(f, 176, 16);
        f->frame = f->slots;
        mark(label());
        lower_node(f->body);
        if (!ended() && f->sym->no_return)
            emit(TRAP, tvoid, 0, 0);
        if (!ended()) {
            Type *t = f->signature->base;
            int x = t->kind == VOID ? 0 : constant(t, 0);
            emit(RET, t, x, 0);
        }
    }
}
char *opname(int op) {
    if (op < 256)
        return fmt("%c", op);
    static char *names[] = {"const",
                            "ret",
                            "var",
                            "deref",
                            "addr",
                            "cast",
                            "call",
                            "cond",
                            "block",
                            "if",
                            "loop",
                            "jmp",
                            "block",
                            "eq",
                            "ne",
                            "le",
                            "ge",
                            "shl",
                            "shr",
                            "and",
                            "or",
                            "update",
                            "load",
                            "store",
                            "mov",
                            "br",
                            "zero",
                            "va_start",
                            "va_arg",
                            "phi",
                            "switch",
                            "literal",
                            "fneg",
                            "complex",
                            "real",
                            "imag",
                            "conj",
                            "ref",
                            "div_scale",
                            "sdiv_pow2",
                            "srem_pow2",
                            "atomic_fetch_add",
                            "atomic_fetch_and",
                            "atomic_fetch_or",
                            "atomic_fetch_xor",
                            "atomic_fence",
                            "atomic_exchange",
                            "atomic_compare_exchange",
                            "stack_alloc",
                            "stack_restore",
                            "stack_mark",
                            "trap"};
    return names[op - NUM];
}
void dump(Function *f) {
    for (; f; f = f->next) {
        fprintf(out, "func %s\n", f->name);
        for (Inst *i = f->first; i; i = i->next) {
            if (i->op == LABEL) {
                fprintf(out, "B%d:\n", i->yes);
                continue;
            }
            fprintf(out, "  ");
            if (i->dst)
                fprintf(out, "v%d = ", i->dst);
            fprintf(out, "%s.%c%d", opname(i->op),
                    i->type->is_complex     ? 'c'
                    : i->type->kind == REAL ? 'f'
                    : i->type->uns          ? 'u'
                                            : 'i',
                    extended(i->type) ? 80 : i->type->size * 8);
            if (i->op == NUM && extended(i->type))
                fprintf(out, " %04x:%016lx", i->exponent, (unsigned long)i->val);
            else if (i->op == NUM)
                fprintf(out, " %ld", i->val);
            if (i->sym)
                fprintf(out, " %s", i->sym->name);
            if (i->x)
                fprintf(out, " v%d", i->x);
            if (i->y)
                fprintf(out, " v%d", i->y);
            if (i->op == SDIV_POW2 || i->op == SREM_POW2)
                fprintf(out, " %ld", i->val);
            for (int j = 0; j < i->argc; j++) {
                if (i->op == PHI)
                    fprintf(out, " [B%d: v%d]", i->incoming[j], i->args[j]);
                else
                    fprintf(out, " v%d", i->args[j]);
            }
            if (i->yes)
                fprintf(out, " B%d", i->yes);
            if (i->no)
                fprintf(out, " B%d", i->no);
            fprintf(out, "\n");
        }
    }
}
static char *describe(Type *t) {
    if (t->kind == VOID)
        return "void";
    if (t->kind == PTR)
        return fmt("%s*%s%s%s%s", describe(t->base), t->ro ? " const" : "",
                   t->vol ? " volatile" : "", t->restricted ? " restrict" : "",
                   t->atomic ? " _Atomic" : "");
    if (t->ro || t->vol || t->atomic) {
        Type plain = *t;
        plain.ro = plain.vol = plain.atomic = 0;
        return fmt("%s%s%s%s", t->ro ? "const " : "", t->vol ? "volatile " : "",
                   t->atomic ? "_Atomic " : "", describe(&plain));
    }
    if (t->bound)
        return fmt("%s[*]", describe(t->base));
    if (t->kind == ARRAY)
        return fmt("%s[%d]", describe(t->base), t->len);
    if (t->kind == FUNC)
        return fmt("fn -> %s", describe(t->base));
    if (t->is_complex)
        return fmt("complex %s", describe(t->base));
    if (t->kind == RECORD)
        return fmt("%s(%d)", t->isunion ? "union" : "struct", t->size);
    if (t->boolean)
        return "bool";
    return fmt("%c%d", t->kind == REAL ? 'f' : t->uns ? 'u' : 'i', extended(t) ? 80 : t->size * 8);
}
static void dump_node(Node *node, int depth) {
    for (Node *x = node; x; x = x->next) {
        for (int j = 0; j < depth; j++)
            fprintf(out, "  ");
        fprintf(out, "%s", x->op == LABEL ? "label" : opname(x->op));
        if (x->sym)
            fprintf(out, " %s", x->sym->name);
        if (x->op == NUM && extended(x->type))
            fprintf(out, " %04x:%016lx", x->exponent, (unsigned long)x->val);
        else if (x->op == NUM)
            fprintf(out, " %ld", x->val);
        if (x->op == UPDATE)
            fprintf(out, " %s%s", opname(x->val), x->post ? " post" : "");
        if (x->label)
            fprintf(out, " B%d", x->label);
        fprintf(out, " : %s\n", describe(x->type));
        dump_node(x->a, depth + 1);
        dump_node(x->b, depth + 1);
        if (x->op != SWITCH)
            dump_node(x->c, depth + 1);
        dump_node(x->d, depth + 1);
    }
}
void dump_ast(Function *f) {
    for (; f; f = f->next) {
        fprintf(out, "%s : %s\n", f->name, describe(f->signature));
        dump_node(f->body, 1);
    }
}
