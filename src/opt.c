#include "iron.h"

int opt, verify_each, report, emit_ssa, phi_count, promoted;
int hoisted, forwarded, cycles, transfers;
static int folded, simplified, reduced, branches, unreachable, dead;

static int terminal(int op) {
    return op == JUMP || op == BR || op == RET || op == TRAP;
}
// Dense block indices are local to one function, while label numbers
// span the whole file. Use a half-full table to avoid scanning all blocks
// for every edge, including on graphs larger than the SSA limit.
static int *lookup(Graph *g, int label) {
    int cap = 2 * g->n + 1;
    int k = (unsigned)label % cap;
    while (g->labels[k] && g->blocks[g->labels[k] - 1].start->yes != label)
        k = (k + 1) % cap;
    return &g->labels[k];
}
static void edge(Graph *g, int src, int label) {
    Block *b = &g->blocks[src];
    int k = *lookup(g, label) - 1;
    if (k < 0)
        fail("IR: invalid target B%d in %s", label, g->fn->name);
    b->succ[b->count++] = k;
    g->blocks[k].npred++;
}
Graph *graph(Function *f) {
    Graph *g = alloc(sizeof(Graph));
    g->fn = f;
    for (Inst *i = f->first; i; i = i->next)
        if (i->op == LABEL)
            g->n++;
    g->blocks = alloc(sizeof(Block) * g->n);
    g->labels = alloc(sizeof(int) * (2 * g->n + 1));
    int k = -1;
    for (Inst *i = f->first; i; i = i->next) {
        if (i->op == LABEL) {
            if (k >= 0 && !g->blocks[k].end)
                fail("IR: missing terminator");
            g->blocks[++k].start = i;
            int *entry = lookup(g, i->yes);
            if (*entry || i->yes <= 0)
                fail("IR: invalid or duplicate block");
            *entry = k + 1;
        } else if (k < 0 || g->blocks[k].end)
            fail("IR: instruction outside block");
        if (terminal(i->op))
            g->blocks[k].end = i;
    }
    for (int j = 0; j < g->n; j++) {
        Inst *t = g->blocks[j].end;
        if (!t)
            fail("IR: unterminated block");
        if (t->yes)
            edge(g, j, t->yes);
        if (t->no)
            edge(g, j, t->no);
        if (g->blocks[j].count != (t->op == BR ? 2 : t->op == JUMP ? 1 : 0))
            fail("IR: invalid terminator");
    }
    for (int j = 0; j < g->n; j++) {
        Block *b = &g->blocks[j];
        b->pred = alloc(b->npred * sizeof(int));
        b->npred = 0;
    }
    for (int j = 0; j < g->n; j++) {
        Block *b = &g->blocks[j];
        for (int e = 0; e < b->count; e++) {
            Block *s = &g->blocks[b->succ[e]];
            s->pred[s->npred++] = j;
        }
    }
    return g;
}
static int count_slots(Function *f) {
    return 1 + f->slots / 8;
}
static void check_slot(Function *f, Type **types, int v) {
    if (v <= 0 || v > f->slots || v % 8 || !types[v / 8])
        fail("IR: invalid v%d in %s", v, f->name);
}
// Each reachable edge must agree on the active dynamic stack scope.
// A return restores the fixed frame directly through the epilogue.
static void verify_stack(Graph *g) {
    Symbol **top = alloc(g->n * sizeof(Symbol *));
    int *queue = alloc(g->n * sizeof(int));
    char *seen = alloc(g->n);
    seen[0] = 1;
    int end = 1;
    for (int j = 0; j < end; j++) {
        int k = queue[j];
        Block *b = &g->blocks[k];
        Symbol *s = top[k];
        for (Inst *i = b->start; i != b->end; i = i->next) {
            if (i->op == STACK_ALLOC || i->op == STACK_MARK) {
                if (i->sym->outer_vla != s)
                    fail("IR: wrong enclosing stack in %s", g->fn->name);
                s = i->sym;
            } else if (i->op == STACK_RESTORE) {
                while (s && s != i->sym)
                    s = s->outer_vla;
                if (!s)
                    fail("IR: unbalanced stack restore in %s", g->fn->name);
                s = s->outer_vla;
            }
        }
        for (int l = 0; l < b->count; l++) {
            int target = b->succ[l];
            if (seen[target]) {
                if (top[target] != s)
                    fail("IR: inconsistent stack join in %s", g->fn->name);
            } else {
                top[target] = s;
                seen[target] = 1;
                queue[end++] = target;
            }
        }
    }
}
// Negate in unsigned arithmetic so the most negative divisor is representable.
static int signed_power(long divisor) {
    unsigned long d = divisor < 0 ? 0UL - (unsigned long)divisor : (unsigned long)divisor;
    return d && !(d & (d - 1));
}
static void verify(Function *f) {
    ArenaMark scratch;
    mark_arena(&scratch);
    Graph *g = graph(f);
    int dynamic = 0;
    Type **types = alloc(count_slots(f) * sizeof(Type *));
    for (Inst *i = f->first; i; i = i->next) {
        if (!i->type)
            fail("IR: missing type");
        if (i->dst) {
            if (i->dst < 0 || i->dst % 8 || i->dst > f->slots)
                fail("IR: invalid frame slot");
            if (types[i->dst / 8] && types[i->dst / 8]->size != i->type->size)
                fail("IR: inconsistent join");
            types[i->dst / 8] = i->type;
        }
    }
    for (Inst *i = f->first; i; i = i->next) {
        if (i->x)
            check_slot(f, types, i->x);
        if (i->y)
            check_slot(f, types, i->y);
        if ((i->op == BR || i->op == STORE || i->op == LOAD || i->op == CALL) && !i->x)
            fail("IR: missing operand");
        if (i->op == STACK_ALLOC || i->op == STACK_RESTORE || i->op == STACK_MARK) {
            dynamic = 1;
            if (!i->sym || !i->sym->local || (i->op == STACK_ALLOC && !i->sym->type->bound) ||
                !i->sym->saved_stack || i->sym->saved_stack > f->slots ||
                (i->op == STACK_ALLOC && (!i->x || types[i->x / 8]->size != 8)) ||
                (i->op != STACK_ALLOC && i->x))
                fail("IR: invalid dynamic stack operation in %s", f->name);
        }
        if (i->op == SDIV_POW2 || i->op == SREM_POW2) {
            if (!i->dst || !i->x || i->y || i->type->kind != INT || i->type->uns || !i->from ||
                i->from->kind != INT || i->from->uns || i->from->size != i->type->size ||
                types[i->x / 8]->size != i->type->size || !signed_power(i->val) ||
                normalize(i->type, i->val) != i->val || i->val == 1 ||
                (i->op == SREM_POW2 && i->val == -1))
                fail("IR: invalid signed power-of-two divisor in %s", f->name);
        }
        if (i->op == STORE && !i->y)
            fail("IR: store without value");
        if (wide_atomic(i)) {
            int snapshot = i->op == LOAD || i->op == EXCHANGE;
            Type *t = i->from ? i->from : i->type;
            if (!cx16 || t->align != 16 || !i->x || (i->op != LOAD && !i->y) ||
                (i->op == COMPARE && i->argc != 1) ||
                (snapshot && (!i->dst || i->result < 16 || i->result % 16 || i->result > f->slots)))
                fail("IR: invalid 16-byte atomic operation in %s", f->name);
        }
        if (i->op == TRAP && (i->type != tvoid || i->dst || i->x || i->y))
            fail("IR: invalid trap");
        if (i->op == RET && i->type != f->signature->base)
            fail("IR: incorrect return in %s", f->name);
        if (i->op == CALL && (!i->from || i->from->kind != FUNC || i->from->base != i->type))
            fail("IR: invalid call signature");
        for (int j = 0; j < i->argc; j++) {
            check_slot(f, types, i->args[j]);
            if (types[i->args[j] / 8]->size != i->types[j]->size && i->types[j]->kind != RECORD)
                fail("IR: argument width mismatch in %s", f->name);
        }
    }
    if (dynamic)
        verify_stack(g);
    rewind_arena(&scratch);
}
int *operand_uses(Function *f) {
    int *u = alloc(count_slots(f) * sizeof(int));
    for (Inst *i = f->first; i; i = i->next) {
        if (i->x)
            u[i->x / 8]++;
        if (i->y)
            u[i->y / 8]++;
        for (int k = 0; k < i->argc; k++)
            u[i->args[k] / 8]++;
    }
    return u;
}
// For integer operations, use unsigned bit patterns at the IR width. Signed
// division needs a bias for negative dividends. Keep the signed divisor
// explicit for instruction selection, even when it is the signed minimum.
// Insert a fresh constant: value numbering may have shared the original.
static int strength(Function *f, Inst *prev, Inst *i, unsigned long c) {
    if (!i->from || i->from->kind != INT || i->type->kind != INT || !i->y)
        return 0;
    int op = i->op;
    int signed_div = (op == '/' || op == '%') && !i->from->uns;
    if ((!c && (op == '*' || op == '&')) || (op == '%' && (c == 1 || (signed_div && c == ~0UL)))) {
        i->op = NUM;
        i->val = i->x = i->y = 0;
        i->from = NULL;
        return 1;
    }
    if (signed_div && !i->type->uns && i->type->size == i->from->size && signed_power(c)) {
        i->op = op == '/' ? SDIV_POW2 : SREM_POW2;
        i->val = c;
        i->y = 0;
        return 1;
    }
    if (op != '*' && !((op == '/' || op == '%') && i->from->uns))
        return 0;
    if (c < 2 || (c & (c - 1)))
        return 0;
    int shift = 0;
    for (unsigned long bits = c; bits > 1; bits >>= 1)
        shift++;
    Inst *literal = alloc(sizeof(Inst));
    literal->op = NUM;
    literal->type = op == '%' ? i->from : tint;
    literal->val = op == '%' ? (long)(c - 1) : shift;
    literal->dst = slot(f, 8, 8);
    prev->next = literal;
    literal->next = i;
    i->op = op == '%' ? '&' : op == '*' ? SHL : SHR;
    i->y = literal->dst;
    return 1;
}
static void fold(Function *f, int final) {
    int n = count_slots(f);
    int *defs = alloc(n * sizeof(int));
    Inst **known = alloc(n * sizeof(Inst *));
    for (Inst *i = f->first; i; i = i->next)
        if (i->dst)
            defs[i->dst / 8]++;
    Inst *prev = NULL;
    for (Inst *i = f->first; i; prev = i, i = i->next) {
        Inst *a = known[i->x / 8], *b = known[i->y / 8];
        if (i->op == BR && a) {
            i->op = JUMP;
            i->x = 0;
            i->yes = a->val ? i->yes : i->no;
            i->no = 0;
            branches++;
            continue;
        }
        if (!i->dst || i->type->kind == REAL || i->type->kind == RECORD ||
            (i->from && i->from->kind == REAL))
            continue;
        if (a && !b && i->y &&
            (i->op == '*' || i->op == '&' || i->op == '+' || i->op == '|' || i->op == '^') &&
            i->from && i->from->kind == INT) {
            int tmp = i->x;
            i->x = i->y;
            i->y = tmp;
            b = a;
            a = NULL;
        }
        long r;
        if (a && (!i->y || b) && evaluate(i->op, i->from, a->val, b ? b->val : 0, &r)) {
            i->op = NUM;
            i->val = r;
            i->x = i->y = 0;
            i->from = NULL;
            folded++;
        } else if (b && ((!b->val && (i->op == '+' || i->op == '-' || i->op == '|' ||
                                      i->op == '^' || i->op == SHL || i->op == SHR)) ||
                         (b->val == 1 && (i->op == '*' || i->op == '/')))) {
            i->op = MOVE;
            i->y = 0;
            i->from = NULL;
            simplified++;
        } else if (final && b && strength(f, prev, i, b->val))
            reduced++;
        if (i->op == NUM && defs[i->dst / 8] == 1) {
            i->val = normalize(i->type, i->val);
            known[i->dst / 8] = i;
        }
    }
}
static void prune(Function *f) {
    ArenaMark scratch;
    mark_arena(&scratch);
    Graph *g = graph(f);
    int *queue = alloc(g->n * sizeof(int));
    int end = 1;
    g->blocks[0].live = 1;
    for (int j = 0; j < end; j++) {
        Block *b = &g->blocks[queue[j]];
        for (int k = 0; k < b->count; k++) {
            Block *to = &g->blocks[b->succ[k]];
            if (!to->live) {
                to->live = 1;
                queue[end++] = b->succ[k];
            }
        }
    }
    Inst **p = &f->first;
    for (int j = 0; j < g->n; j++) {
        Block *b = &g->blocks[j];
        if (b->live) {
            *p = b->start;
            f->last = b->end;
            p = &b->end->next;
        } else
            unreachable++;
    }
    *p = NULL;
    rewind_arena(&scratch);
}
static int discardable(Inst *i) {
    if (!i->dst || i->op == CALL || i->op == VAARG || i->op >= FETCH)
        return 0;
    if (i->op == LOAD && (i->type->vol || i->type->atomic))
        return 0;
    return 1;
}
static void eliminate(Function *f) {
    ArenaMark scratch;
    mark_arena(&scratch);
    int *u = operand_uses(f);
    int changed = 1;
    while (changed) {
        changed = 0;
        Inst **p = &f->first;
        while (*p) {
            Inst *i = *p;
            if (discardable(i) && !u[i->dst / 8]) {
                if (i->x)
                    u[i->x / 8]--;
                if (i->y)
                    u[i->y / 8]--;
                *p = i->next;
                dead++;
                changed = 1;
            } else
                p = &i->next;
        }
    }
    rewind_arena(&scratch);
}
void optimize(Function *f) {
    long before = 0, after = 0;
    forwarded = cycles = transfers = 0;
    hoisted = assigned = spills = 0;
    propagated = numbered = promoted = phi_count = 0;
    folded = simplified = reduced = branches = unreachable = dead = 0;
    for (; f; f = f->next) {
        verify(f);
        if (!opt) {
            before += align_up(f->slots, 16);
            after = before;
            continue;
        }
        fold(f, 0);
        if (verify_each)
            verify(f);
        prune(f);
        if (verify_each)
            verify(f);
        eliminate(f);
        if (verify_each)
            verify(f);
        ssa(f);
        if (emit_ssa)
            continue;
        if (verify_each)
            verify(f);
        fold(f, 1);
        if (verify_each)
            verify(f);
        prune(f);
        if (verify_each)
            verify(f);
        eliminate(f);
        verify(f);
        allocate_registers(f);
        before += align_up(f->slots, 16);
        after += align_up(f->frame, 16);
    }
    if (report)
        fprintf(stderr,
                "O%d: folded %d, simplified %d, reduced %d, branches %d, unreachable blocks %d, "
                "dead values "
                "%d, promoted %d, phis %d, propagated %d, reused %d, hoisted %d, register values "
                "%d, spills %d, fixed frames %ld -> %ld bytes, forwarded %d, phi transfers %d, "
                "cycle saves %d\n",
                opt, folded, simplified, reduced, branches, unreachable, dead, promoted, phi_count,
                propagated, numbered, hoisted, assigned, spills, before, after, forwarded,
                transfers, cycles);
}
// A reference may come from an instruction or a static initializer.
// Enqueue each definition once, including mutually recursive functions
// and tables containing pointers to themselves.
static void retain(Symbol *s, Symbol **queue, int *count) {
    if (s && !s->local && s->defined && !s->live) {
        s->live = 1;
        queue[(*count)++] = s;
    }
}
Function *retain_definitions(Function *functions) {
    ArenaMark mark;
    mark_arena(&mark);
    int total = 0, count = 0;
    for (Symbol *s = globals; s; s = s->next)
        total++;
    Symbol **queue = alloc((total + 1) * sizeof(Symbol *));
    for (Function *f = functions; f; f = f->next)
        f->sym->definition = f;
    for (Symbol *s = globals; s; s = s->next) {
        // At -O0 preserve ordinary static definitions. Header inline
        // functions and their private constants still need a live use.
        Symbol *owner = s->owner ? s->owner : s;
        if (!s->internal || (!opt && !owner->inline_declaration))
            retain(s, queue, &count);
    }
    for (int j = 0; j < count; j++) {
        Symbol *s = queue[j];
        for (Reloc *r = s->relocs; r; r = r->next)
            retain(r->sym, queue, &count);
        if (s->definition)
            for (Inst *i = s->definition->first; i; i = i->next)
                retain(i->sym, queue, &count);
    }
    rewind_arena(&mark);
    int code = 0, data = 0;
    for (Function **p = &functions; *p;) {
        Function *f = *p;
        if (f->sym->live)
            p = &f->next;
        else {
            *p = f->next;
            code++;
        }
    }
    for (Symbol **p = &globals; *p;) {
        Symbol *s = *p;
        if (s->defined && !s->live) {
            *p = s->next;
            if (!s->definition)
                data++;
        } else
            p = &s->next;
    }
    if (report)
        fprintf(stderr, "removed %d internal functions and %d data objects\n", code, data);
    return functions;
}
void dump_cfg(Function *f) {
    fprintf(out, "digraph IronC {\n");
    for (; f; f = f->next) {
        Graph *g = graph(f);
        for (int j = 0; j < g->n; j++) {
            Block *b = &g->blocks[j];
            int id = b->start->yes;
            fprintf(out, "  B%d [label=\"%s B%d\"];\n", id, f->name, id);
            for (int k = 0; k < b->count; k++)
                fprintf(out, "  B%d -> B%d [label=\"%s\"];\n", id, g->blocks[b->succ[k]].start->yes,
                        b->count == 1 ? ""
                        : k           ? "false"
                                      : "true");
        }
    }
    fprintf(out, "}\n");
}
