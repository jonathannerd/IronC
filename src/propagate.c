#include "iron.h"

// Sparse conditional constant propagation. A value moves at most twice,
// from unknown to a constant and finally to varying. Only changes to an
// executable edge or to an operand schedule work on its users.
enum { UNKNOWN, KNOWN, VARYING };
typedef struct Use Use;
typedef struct Task Task;
typedef struct Lattice Lattice;
typedef struct Solver Solver;
struct Use {
    Task *task;
    Use *next;
};
struct Task {
    Inst *i;
    int block, queued;
    Task *next, *pending;
};
struct Lattice {
    int state;
    long bits;
    Use *uses;
};
struct Solver {
    Graph *g;
    Task **lists, *todo;
    Lattice *values;
    char *edges, *live;
};
int propagated, numbered;

static void enqueue(Solver *s, Task *t) {
    if (t->queued || !s->live[t->block])
        return;
    t->queued = 1;
    t->pending = s->todo;
    s->todo = t;
}
static void depend(Solver *s, Task *t, int id) {
    if (!id)
        return;
    Lattice *v = &s->values[id / 8];
    Use *u = alloc(sizeof(Use));
    u->task = t;
    u->next = v->uses;
    v->uses = u;
}
static int merge(Lattice *v, int state, long bits) {
    if (!state || v->state == VARYING || (v->state == KNOWN && state == KNOWN && v->bits == bits))
        return 0;
    v->state = v->state == KNOWN ? VARYING : state;
    v->bits = bits;
    return 1;
}
static void enable(Solver *s, int src, int k) {
    if (s->edges[2 * src + k])
        return;
    s->edges[2 * src + k] = 1;
    int dest = s->g->blocks[src].succ[k];
    int first = !s->live[dest];
    s->live[dest] = 1;
    for (Task *t = s->lists[dest]; t; t = t->next)
        if (first || t->i->op == PHI)
            enqueue(s, t);
}
static int arrives(Solver *s, int src, int dest) {
    Block *b = &s->g->blocks[src];
    for (int k = 0; k < b->count; k++)
        if (b->succ[k] == dest && s->edges[2 * src + k])
            return 1;
    return 0;
}
static void transfer(Solver *s, Task *t) {
    Inst *i = t->i;
    Lattice *x = &s->values[i->x / 8], *y = &s->values[i->y / 8];
    if (i->op == JUMP) {
        enable(s, t->block, 0);
        return;
    }
    if (i->op == BR) {
        if (x->state == VARYING) {
            enable(s, t->block, 0);
            enable(s, t->block, 1);
        } else if (x->state == KNOWN)
            enable(s, t->block, !x->bits);
        return;
    }
    if (!i->dst)
        return;
    Lattice *v = &s->values[i->dst / 8];
    if (v->state == VARYING)
        return;
    int state = VARYING;
    long bits = 0;
    if (i->type->kind == REAL || i->type->kind == RECORD || (i->from && i->from->kind == REAL)) {
        state = VARYING;
    } else if (i->op == PHI) {
        Lattice m = {0};
        Block *b = &s->g->blocks[t->block];
        for (int p = 0; p < b->npred; p++) {
            if (!arrives(s, b->pred[p], t->block))
                continue;
            Lattice *in = &s->values[i->args[p] / 8];
            merge(&m, in->state, in->bits);
        }
        state = m.state;
        bits = m.bits;
    } else if (i->op == NUM) {
        bits = i->val;
        state = KNOWN;
    } else if (i->op == CAST || i->op == MOVE || i->y) {
        if (x->state == UNKNOWN || (i->y && y->state == UNKNOWN))
            state = UNKNOWN;
        else if (x->state == KNOWN && (!i->y || y->state == KNOWN) &&
                 evaluate(i->op, i->from, x->bits, y->bits, &bits))
            state = KNOWN;
    }
    if (state == KNOWN)
        bits = normalize(i->type, bits);
    if (merge(v, state, bits)) {
        for (Use *u = v->uses; u; u = u->next)
            enqueue(s, u->task);
    }
}
static void rewrite(Solver *s) {
    for (int j = 0; j < s->g->n; j++) {
        Block *b = &s->g->blocks[j];
        Inst *prev = b->start, *constants = NULL;
        while (prev->next != b->end) {
            Inst *i = prev->next;
            Lattice *v = &s->values[i->dst / 8];
            if (i->op == NUM || v->state != KNOWN) {
                prev = i;
                continue;
            }
            if (i->op == PHI) {
                prev->next = i->next;
                i->next = constants;
                constants = i;
            } else
                prev = i;
            i->op = NUM;
            i->val = v->bits;
            i->x = i->y = i->argc = 0;
            i->from = NULL;
            propagated++;
        }
        prev = b->start;
        while (prev->next->op == PHI)
            prev = prev->next;
        while (constants) {
            Inst *i = constants;
            constants = constants->next;
            i->next = prev->next;
            prev->next = i;
        }
    }
}
void propagate(Graph *g) {
    ArenaMark scratch;
    mark_arena(&scratch);
    Solver s = {0};
    s.g = g;
    s.values = alloc((1 + g->fn->slots / 8) * sizeof(Lattice));
    s.live = alloc(g->n);
    s.edges = alloc(2 * g->n);
    s.lists = alloc(g->n * sizeof(Task *));
    for (int j = 0; j < g->n; j++) {
        Block *b = &g->blocks[j];
        for (Inst *i = b->start->next; i != b->end->next; i = i->next) {
            Task *t = alloc(sizeof(Task));
            t->i = i;
            t->block = j;
            t->next = s.lists[j];
            s.lists[j] = t;
            depend(&s, t, i->x);
            depend(&s, t, i->y);
            if (i->op == PHI)
                for (int k = 0; k < i->argc; k++)
                    depend(&s, t, i->args[k]);
        }
    }
    s.live[0] = 1;
    for (Task *t = s.lists[0]; t; t = t->next)
        enqueue(&s, t);
    while (s.todo) {
        Task *t = s.todo;
        s.todo = t->pending;
        t->queued = 0;
        transfer(&s, t);
    }
    rewrite(&s);
    rewind_arena(&scratch);
}

// Exact-expression numbering, scoped to one basic block. No loads, calls,
// observable accesses or floating operations are candidates.
static int reusable(Inst *i) {
    if (!i->dst || i->op >= FETCH || i->type->kind == REAL || (i->from && i->from->kind == REAL))
        return 0;
    return i->op == NUM || i->op == ADDR || i->op == CAST || (i->y && i->op != STORE);
}
void number_values(Graph *g) {
    int n = g->fn->slots / 8 + 1;
    int *alias = alloc(n * sizeof(int));
    for (int k = 0; k < n; k++)
        alias[k] = k * 8;
    for (int j = 0; j < g->n; j++) {
        Inst *table[257] = {0};
        Block *b = &g->blocks[j];
        for (Inst *i = b->start->next; i != b->end->next; i = i->next) {
            i->x = alias[i->x / 8];
            i->y = alias[i->y / 8];
            for (int k = 0; k < i->argc; k++)
                i->args[k] = alias[i->args[k] / 8];
            if (!reusable(i))
                continue;
            unsigned long hash = i->op + 31UL * i->x + 137UL * i->y + (unsigned long)i->val;
            int index = hash % 257;
            Inst *a = table[index];
            if (a && a->op == i->op && a->type == i->type && a->from == i->from && a->x == i->x &&
                a->y == i->y && a->sym == i->sym && a->val == i->val) {
                alias[i->dst / 8] = a->dst;
                numbered++;
            } else
                table[index] = i;
        }
    }
}
