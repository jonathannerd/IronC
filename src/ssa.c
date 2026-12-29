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
        x->sibling = b[x->idom].child;
        b[x->idom].child = j;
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
typedef struct Site Site;
typedef struct Change Change;
struct Site {
    int block;
    Site *next;
};
struct Variable {
    int key, local, version;
    Type *type;
    Site *definitions, *reads;
    Variable *next;
};
struct Change {
    Variable *variable;
    int previous;
    Change *next;
};
typedef struct {
    Graph *graph;
    int limit;
    Variable **map;
    int *queue, *live, *defined, *placed;
} Promotion;

static void record_site(Site **list, int j) {
    if (*list && (*list)->block == j)
        return;
    Site *s = alloc(sizeof(Site));
    s->block = j;
    s->next = *list;
    *list = s;
}
static Variable *lookup_variable(Promotion *p, int id, int local) {
    if (!id || id / 8 >= p->limit)
        return NULL;
    Variable *v = p->map[id / 8];
    return v && v->local == local ? v : NULL;
}
static void record_read(Variable *v, int j) {
    if (v && (!v->definitions || v->definitions->block != j))
        record_site(&v->reads, j);
}
// Collect uses that can see a definition from outside the block. A read
// after a local definition cannot make the incoming value live.
static void sites(Promotion *p) {
    Graph *g = p->graph;
    for (int j = 0; j < g->n; j++) {
        Block *b = &g->blocks[j];
        for (Inst *i = b->start->next; i != b->end->next; i = i->next) {
            record_read(lookup_variable(p, i->x, 0), j);
            record_read(lookup_variable(p, i->y, 0), j);
            for (int k = 0; k < i->argc; k++)
                record_read(lookup_variable(p, i->args[k], 0), j);
            if (i->op == LOAD)
                record_read(lookup_variable(p, i->x, 1), j);
            Variable *v =
                i->op == STORE ? lookup_variable(p, i->x, 1) : lookup_variable(p, i->dst, 0);
            if (v)
                record_site(&v->definitions, j);
        }
    }
}
static void place_phis(Promotion *p, Variable *v) {
    Graph *g = p->graph;
    int *queue = p->queue, end = 0, tag = v->key;
    // Reuse the block tables for each variable using its unique slot index.
    for (Site *s = v->definitions; s; s = s->next)
        p->defined[s->block] = tag;
    for (Site *s = v->reads; s; s = s->next) {
        p->live[s->block] = tag;
        queue[end++] = s->block;
    }
    for (int k = 0; k < end; k++) {
        Block *b = &g->blocks[queue[k]];
        for (int l = 0; l < b->npred; l++) {
            int j = b->pred[l];
            if (p->live[j] != tag && p->defined[j] != tag) {
                p->live[j] = tag;
                queue[end++] = j;
            }
        }
    }
    // Iterated dominance frontier, restricted to live-in blocks.
    end = 0;
    for (Site *s = v->definitions; s; s = s->next)
        queue[end++] = s->block;
    for (int k = 0; k < end; k++) {
        Block *b = &g->blocks[queue[k]];
        for (int j = 0; j < g->n; j++) {
            if (!b->front[j] || p->live[j] != tag || p->placed[j] == tag)
                continue;
            p->placed[j] = tag;
            Block *to = &g->blocks[j];
            Inst *phi = make(PHI, v->type, slot(g->fn, 8, 8), 0);
            phi->result = tag;
            phi->argc = to->npred;
            phi->args = alloc(phi->argc * sizeof(int));
            phi->incoming = alloc(phi->argc * sizeof(int));
            for (int l = 0; l < phi->argc; l++)
                phi->incoming[l] = g->blocks[to->pred[l]].start->yes;
            phi->next = to->start->next;
            to->start->next = phi;
            phi_count++;
            if (p->defined[j] != tag)
                queue[end++] = j;
        }
    }
}
static void save_version(Change **log, Variable *v, int version) {
    Change *c = alloc(sizeof(Change));
    c->variable = v;
    c->previous = v->version;
    c->next = *log;
    *log = c;
    v->version = version;
}
static void rename_operand(Promotion *p, int *id) {
    Variable *v = lookup_variable(p, *id, 0);
    if (v)
        *id = v->version;
}
// Rename all variables in one dominator-tree walk. Roll back just the
// changes made here, so siblings see the same incoming versions.
static void rename_tree(Promotion *p, int j) {
    Graph *g = p->graph;
    Block *b = &g->blocks[j];
    Change *log = NULL;
    for (Inst *i = b->start->next; i != b->end->next; i = i->next) {
        if (i->op == PHI) {
            save_version(&log, p->map[i->result], i->dst);
            continue;
        }
        Variable *local = lookup_variable(p, i->x, 1);
        Variable *v = lookup_variable(p, i->dst, 0);
        rename_operand(p, &i->x);
        rename_operand(p, &i->y);
        for (int k = 0; k < i->argc; k++)
            rename_operand(p, &i->args[k]);
        if (local && i->op == STORE) {
            v = local;
            i->op = MOVE;
            i->x = i->y;
            i->y = 0;
        } else if (local && i->op == LOAD) {
            i->op = MOVE;
            i->x = local->version;
        }
        if (v) {
            i->dst = slot(g->fn, 8, 8);
            save_version(&log, v, i->dst);
        }
    }
    for (int k = 0; k < b->count; k++) {
        Block *to = &g->blocks[b->succ[k]];
        for (int l = 0; l < to->npred; l++) {
            if (to->pred[l] != j)
                continue;
            for (Inst *phi = to->start->next; phi->op == PHI; phi = phi->next)
                phi->args[l] = p->map[phi->result]->version;
        }
    }
    for (int k = b->child; k; k = g->blocks[k].sibling)
        rename_tree(p, k);
    for (Change *c = log; c; c = c->next)
        c->variable->version = c->previous;
}
static int candidate(Function *f, Symbol *s) {
    if (!s->local || s->type->vol || s->type->atomic || extended(s->type) ||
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
    ArenaMark scratch;
    mark_arena(&scratch);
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
    rewind_arena(&scratch);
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
    Promotion p = {0};
    p.graph = g;
    p.limit = n;
    p.map = alloc(n * sizeof(Variable *));
    p.queue = alloc(g->n * sizeof(int));
    p.live = alloc(g->n * sizeof(int));
    p.defined = alloc(g->n * sizeof(int));
    p.placed = alloc(g->n * sizeof(int));
    Variable *list = NULL;
    for (Inst *i = f->first; i; i = i->next) {
        int key = i->dst / 8;
        if (!key || p.map[key])
            continue;
        Symbol *s = address[key];
        if (s && !s->escapes) {
            if (s->promotion) {
                p.map[key] = p.map[s->promotion];
                continue;
            }
            s->promotion = key;
        } else if (defs[key] <= 1)
            continue;
        Variable *v = alloc(sizeof(Variable));
        v->key = key;
        v->local = s != NULL;
        v->type = s ? s->type : i->type;
        v->next = list;
        list = v;
        p.map[key] = v;
    }
    sites(&p);
    for (Variable *v = list; v; v = v->next) {
        place_phis(&p, v);
        // An indeterminate read still needs a dominating IR definition.
        Inst *init = make(NUM, v->type, slot(f, 8, 8), 0);
        if (extended(v->type))
            init->result = object_home(f, v->type);
        init->next = f->first->next;
        f->first->next = init;
        v->version = init->dst;
        promoted++;
    }
    rename_tree(&p, 0);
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
