#include "iron.h"

// Cooper, Harvey and Kennedy: compute immediate dominators in reverse
// postorder. Only reachable blocks enter this pass.
static void visit(Graph *g, int j, int *order, int *end) {
    Block *b = &g->blocks[j];
    if (b->live)
        return;
    b->live = 1;
    for (int k = 0; k < b->count; k++)
        visit(g, b->succ[k], order, end);
    b->rank = --*end;
    order[*end] = j;
}
static int meet(Block *b, int x, int y) {
    while (x != y) {
        while (b[x].rank > b[y].rank)
            x = b[x].idom;
        while (b[y].rank > b[x].rank)
            y = b[y].idom;
    }
    return x;
}
static void dominance(Graph *g) {
    Block *b = g->blocks;
    int *order = alloc(g->n * sizeof(int)), end = g->n;
    visit(g, 0, order, &end);
    if (end)
        fail("SSA: unexpected unreachable block");
    for (int j = 0; j < g->n; j++) {
        b[j].idom = j ? -1 : 0;
        b[j].front = alloc(g->n);
    }
    int changed = 1;
    while (changed) {
        changed = 0;
        for (int k = 1; k < g->n; k++) {
            Block *x = &b[order[k]];
            int dom = -1;
            for (int p = 0; p < x->npred; p++) {
                int j = x->pred[p];
                if (b[j].idom >= 0)
                    dom = dom < 0 ? j : meet(b, dom, j);
            }
            if (dom != x->idom) {
                x->idom = dom;
                changed = 1;
            }
        }
    }
    for (int j = 1; j < g->n; j++) {
        Block *x = &b[j];
        if (x->npred < 2)
            continue;
        for (int p = 0; p < x->npred; p++) {
            for (int r = x->pred[p]; r != x->idom; r = b[r].idom)
                b[r].front[j] = 1;
        }
    }
}
static Inst *make(int op, Type *t, int dst, int x) {
    Inst *i = alloc(sizeof(Inst));
    i->op = op;
    i->type = t;
    i->dst = dst;
    i->x = x;
    return i;
}
typedef struct Variable Variable;
struct Variable {
    Symbol *sym;
    Type *type;
    int old, limit;
    Symbol **address;
    Inst **phis;
};
static int memory_ref(Variable *v, Inst *i) {
    return v->sym && i->x && i->x < v->limit && v->address[i->x / 8] == v->sym;
}
static int defines(Variable *v, Inst *i) {
    if (v->sym)
        return i->op == STORE && memory_ref(v, i);
    return i->dst == v->old;
}
static void rename_tree(Graph *g, int j, Variable *v, int version) {
    Block *b = &g->blocks[j];
    if (v->phis[j])
        version = v->phis[j]->dst;
    for (Inst *i = b->start->next; i != b->end->next; i = i->next) {
        if (i->op == PHI)
            continue;
        if (v->old) {
            if (i->x == v->old)
                i->x = version;
            if (i->y == v->old)
                i->y = version;
            for (int k = 0; k < i->argc; k++)
                if (i->args[k] == v->old)
                    i->args[k] = version;
        }
        if (defines(v, i)) {
            if (v->sym) {
                i->op = MOVE;
                i->x = i->y;
                i->y = 0;
            }
            version = i->dst = slot(g->fn, 8, 8);
        } else if (i->op == LOAD && memory_ref(v, i)) {
            i->op = MOVE;
            i->x = version;
        }
    }
    for (int k = 0; k < b->count; k++) {
        int dest = b->succ[k];
        Inst *phi = v->phis[dest];
        if (!phi)
            continue;
        Block *to = &g->blocks[dest];
        for (int p = 0; p < to->npred; p++)
            if (to->pred[p] == j)
                phi->args[p] = version;
    }
    for (int k = 1; k < g->n; k++)
        if (g->blocks[k].idom == j)
            rename_tree(g, k, v, version);
}
static void promote_one(Graph *g, Variable *v) {
    int *work = alloc(g->n * sizeof(int));
    char *seen = alloc(g->n);
    v->phis = alloc(g->n * sizeof(Inst *));
    int end = 0;
    for (int j = 0; j < g->n; j++) {
        Block *b = &g->blocks[j];
        for (Inst *i = b->start->next; i != b->end; i = i->next) {
            if (defines(v, i)) {
                seen[j] = 1;
                work[end++] = j;
                break;
            }
        }
    }
    if (!end)
        return;
    // Iterated dominance frontier (Cytron et al.).
    for (int k = 0; k < end; k++) {
        Block *b = &g->blocks[work[k]];
        for (int j = 0; j < g->n; j++) {
            if (!b->front[j] || v->phis[j])
                continue;
            Block *to = &g->blocks[j];
            Inst *i = make(PHI, v->type, slot(g->fn, 8, 8), 0);
            i->argc = to->npred;
            i->args = alloc(i->argc * sizeof(int));
            i->incoming = alloc(i->argc * sizeof(int));
            for (int p = 0; p < i->argc; p++)
                i->incoming[p] = g->blocks[to->pred[p]].start->yes;
            i->next = to->start->next;
            to->start->next = i;
            v->phis[j] = i;
            phi_count++;
            if (!seen[j]) {
                seen[j] = 1;
                work[end++] = j;
            }
        }
    }
    // The initial version only reaches reads of an indeterminate local,
    // or unused inputs of an unpruned phi. Give it a concrete bit pattern.
    Inst *init = make(NUM, v->type, slot(g->fn, 8, 8), 0);
    if (extended(v->type))
        init->result = object_home(g->fn, v->type);
    init->next = g->fn->first->next;
    g->fn->first->next = init;
    rename_tree(g, 0, v, init->dst);
    promoted++;
}
static int candidate(Function *f, Symbol *s) {
    if (!s->local || s->type->vol || extended(s->type) ||
        (s->type->kind != INT && s->type->kind != PTR && s->type->kind != REAL))
        return 0;
    for (Symbol *p = f->params; p; p = p->param)
        if (p == s)
            return 0;
    return 1;
}
static void check_use(Graph *g, int *def, int *pos, int slot_id, int block, int order) {
    if (!slot_id)
        return;
    int j = slot_id / 8;
    if (!def[j] || meet(g->blocks, def[j] - 1, block) != def[j] - 1 ||
        (def[j] - 1 == block && pos[j] >= order))
        fail("SSA: v%d fails dominance in %s", slot_id, g->fn->name);
}
static void verify_ssa(Graph *g) {
    int n = 1 + g->fn->slots / 8;
    int *def = alloc(n * sizeof(int)), *pos = alloc(n * sizeof(int));
    for (int j = 0; j < g->n; j++) {
        Block *b = &g->blocks[j];
        int order = 0;
        for (Inst *i = b->start; i != b->end; i = i->next) {
            order++;
            if (!i->dst)
                continue;
            if (def[i->dst / 8])
                fail("SSA: duplicate v%d", i->dst);
            def[i->dst / 8] = j + 1;
            pos[i->dst / 8] = order;
        }
    }
    for (int j = 0; j < g->n; j++) {
        Block *b = &g->blocks[j];
        int order = 0;
        for (Inst *i = b->start; i != b->end->next; i = i->next) {
            order++;
            check_use(g, def, pos, i->x, j, order);
            check_use(g, def, pos, i->y, j, order);
            if (i->op == PHI && i->argc != b->npred)
                fail("SSA: incorrect phi arity");
            for (int k = 0; k < i->argc; k++) {
                if (i->op == PHI) {
                    if (!i->args[k] || i->incoming[k] != g->blocks[b->pred[k]].start->yes)
                        fail("SSA: invalid incoming edge");
                    check_use(g, def, pos, i->args[k], b->pred[k], 1000000000);
                } else
                    check_use(g, def, pos, i->args[k], j, order);
            }
        }
    }
}
static void promote(Graph *g) {
    Function *f = g->fn;
    int n = 1 + f->slots / 8;
    Symbol **address = alloc(n * sizeof(Symbol *));
    int *defs = alloc(n * sizeof(int));
    for (Inst *i = f->first; i; i = i->next) {
        if (i->op == ADDR && candidate(f, i->sym))
            address[i->dst / 8] = i->sym;
        if (i->dst)
            defs[i->dst / 8]++;
    }
    // Any use except an exact, direct load/store disqualifies the object.
    for (Inst *i = f->first; i; i = i->next) {
        Symbol *s = address[i->x / 8];
        if (s && ((i->op != LOAD && i->op != STORE) || i->type != s->type))
            s->escapes = 1;
        if (address[i->y / 8])
            address[i->y / 8]->escapes = 1;
        for (int k = 0; k < i->argc; k++) {
            s = address[i->args[k] / 8];
            if (s)
                s->escapes = 1;
        }
    }
    for (Inst *i = f->first; i; i = i->next) {
        if (!i->dst || i->dst / 8 >= n)
            continue;
        Variable v = {0};
        v.address = address;
        v.limit = n * 8;
        Symbol *s = address[i->dst / 8];
        if (s && !s->escapes) {
            s->escapes = 1;
            v.sym = s;
            v.type = s->type;
        } else if (defs[i->dst / 8] > 1) {
            v.old = i->dst;
            v.type = i->type;
        } else
            continue;
        promote_one(g, &v);
    }
    verify_ssa(g);
}
// Preserve simultaneous semantics by staging every incoming value before
// writing any destination. Split conditional edges to keep copies edge-local.
static void copies(Graph *g, int j, int p) {
    Block *to = &g->blocks[j], *from = &g->blocks[to->pred[p]];
    Inst *first = to->start->next;
    if (first->op != PHI)
        return;
    Inst *before = from->start;
    while (before->next != from->end)
        before = before->next;
    Inst *after = from->end;
    if (from->count == 2) {
        int id = label();
        if (after->yes == to->start->yes)
            after->yes = id;
        else if (after->no == to->start->yes)
            after->no = id;
        else
            fail("SSA: lost edge");
        before = make(LABEL, tvoid, 0, 0);
        before->yes = id;
        g->fn->last->next = before;
        after = make(JUMP, tvoid, 0, 0);
        after->yes = to->start->yes;
        g->fn->last = after;
    }
    for (Inst *i = first; i->op == PHI; i = i->next) {
        i->result = slot(g->fn, 8, 8);
        before = before->next = make(MOVE, i->type, i->result, i->args[p]);
    }
    for (Inst *i = first; i->op == PHI; i = i->next)
        before = before->next = make(MOVE, i->type, i->dst, i->result);
    before->next = after;
}
static void destroy(Graph *g) {
    for (int j = 0; j < g->n; j++) {
        Block *b = &g->blocks[j];
        for (int p = 0; p < b->npred; p++)
            copies(g, j, p);
    }
    for (int j = 0; j < g->n; j++) {
        Inst *start = g->blocks[j].start;
        while (start->next->op == PHI)
            start->next = start->next->next;
    }
}
// Find natural loops by their backedges and hoist non-trapping operations
// only when a unique unconditional preheader already exists.
static int movable(Inst *i) {
    if (!i->dst || i->op >= FETCH || i->type->kind == REAL || i->type->kind == RECORD ||
        (i->from && i->from->kind == REAL))
        return 0;
    if (i->op == NUM || i->op == ADDR || i->op == MOVE || i->op == CAST)
        return 1;
    return i->y && i->op != '/' && i->op != '%';
}
static void hoist(Graph *g) {
    Block *b = g->blocks;
    int *where = alloc((g->fn->slots / 8 + 1) * sizeof(int));
    for (int j = 0; j < g->n; j++)
        for (Inst *i = b[j].start; i != b[j].end; i = i->next)
            if (i->dst)
                where[i->dst / 8] = j;
    int *queue = alloc(g->n * sizeof(int));
    char *inside = alloc(g->n);
    for (int head = 1; head < g->n; head++) {
        if (b[head].npred < 2)
            continue;
        int end = 0, pre = -1, exits = 0;
        memset(inside, 0, g->n);
        inside[head] = 1;
        for (int k = 0; k < b[head].npred; k++) {
            int p = b[head].pred[k];
            if (meet(b, p, head) == head) {
                if (!inside[p]) {
                    inside[p] = 1;
                    queue[end++] = p;
                }
            } else {
                pre = p;
                exits++;
            }
        }
        if (exits != 1 || b[pre].count != 1)
            continue;
        for (int k = 0; k < end; k++) {
            Block *x = &b[queue[k]];
            for (int p = 0; p < x->npred; p++) {
                int j = x->pred[p];
                if (!inside[j]) {
                    inside[j] = 1;
                    queue[end++] = j;
                }
            }
        }
        Inst *before = b[pre].start;
        while (before->next != b[pre].end)
            before = before->next;
        int changed = 1;
        while (changed) {
            changed = 0;
            for (int j = 0; j < g->n; j++) {
                if (!inside[j])
                    continue;
                Inst *prev = b[j].start;
                while (prev->next != b[j].end) {
                    Inst *i = prev->next;
                    if (!movable(i) || (i->x && inside[where[i->x / 8]]) ||
                        (i->y && inside[where[i->y / 8]])) {
                        prev = i;
                        continue;
                    }
                    prev->next = i->next;
                    i->next = before->next;
                    before->next = i;
                    before = i;
                    where[i->dst / 8] = pre;
                    changed = 1;
                    hoisted++;
                }
            }
        }
    }
}

void ssa(Function *f) {
    Graph *g = graph(f);
    // Bound the dense frontier matrix on extremely large functions.
    if (g->n > 1024) {
        if (emit_ssa)
            fail("SSA dump limited to 1024 blocks per function");
        return;
    }
    dominance(g);
    promote(g);
    if (!emit_ssa) {
        propagate(g);
        if (verify_each)
            verify_ssa(g);
        number_values(g);
        if (verify_each)
            verify_ssa(g);
        hoist(g);
        if (verify_each)
            verify_ssa(g);
        destroy(g);
    }
}
