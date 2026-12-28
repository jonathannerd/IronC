#include "iron.h"

// Local linear scan. A live range that crosses a control-flow edge or
// call stays in its reserved home. Caller-saved scratch registers can
// therefore be used without changing the ABI or inserting save/restore.
typedef struct Range Range;
struct Range {
    int region, block, first, last, external, memory;
};
int assigned, spills;
static void touch(Range *ranges, int id, int region, int block, int pos, int memory) {
    if (!id)
        return;
    Range *r = &ranges[id / 8];
    if (r->block != block || !r->first)
        r->external = 1;
    if (memory || r->region != region)
        r->memory = 1;
    r->last = pos;
}
// Keep object addresses, ABI storage and dynamic stack marks unchanged.
// A single-definition temporary confined to one block can give back its
// home after its last read. Edge values keep distinct homes even on loops.
typedef struct Homes Homes;
struct Homes {
    Function *fn;
    Range *ranges;
    int *available, count;
};
static void expire(Homes *h, int v, int pos) {
    if (!v)
        return;
    int k = v / 8;
    Range *r = &h->ranges[k];
    if (!r->external && r->last == pos && !h->fn->reg[k]) {
        h->available[h->count++] = h->fn->homes[k];
        r->last = 0; // The same instruction may read this value twice.
    }
}
static void compact(Function *f, Range *ranges, int n) {
    f->frame = align_up(f->frame, 8);
    f->homes = alloc(n * sizeof(int));
    Homes h = {f, ranges, alloc(n * sizeof(int)), 0};
    int pos = 0;
    for (Inst *i = f->first; i; i = i->next) {
        pos++;
        // All operands are read before the result is written.
        expire(&h, i->x, pos);
        expire(&h, i->y, pos);
        for (int j = 0; j < i->argc; j++)
            expire(&h, i->args[j], pos);
        int k = i->dst / 8;
        if (!k || f->reg[k] || f->homes[k])
            continue;
        if (!ranges[k].external && h.count)
            f->homes[k] = h.available[--h.count];
        else {
            f->frame += 8;
            f->homes[k] = f->frame;
        }
        if (!ranges[k].external && !ranges[k].last)
            h.available[h.count++] = f->homes[k];
    }
}
void allocate_registers(Function *f) {
    int n = f->slots / 8 + 1;
    Range *ranges = alloc(n * sizeof(Range));
    f->reg = alloc(n * sizeof(int));
    int region = 0, block = 0, pos = 0;
    for (Inst *i = f->first; i; i = i->next) {
        if (i->op == LABEL)
            block++;
        pos++;
        touch(ranges, i->x, region, block, pos, i->op == CALL);
        touch(ranges, i->y, region, block, pos, 0);
        for (int k = 0; k < i->argc; k++)
            touch(ranges, i->args[k], region, block, pos, 1);
        if (i->op == CALL)
            region++;
        if (i->dst) {
            Range *r = &ranges[i->dst / 8];
            if (r->first)
                r->external = 1;
            r->first = pos;
            r->region = region;
            r->block = block;
        }
    }
    int active[4] = {0};
    for (Inst *i = f->first; i; i = i->next) {
        if (!i->dst)
            continue;
        int slot_id = i->dst / 8;
        Range *r = &ranges[slot_id];
        if (r->external || r->memory || !r->last)
            continue;
        int far = 0;
        for (int j = 0; j < 4; j++) {
            if (ranges[active[j]].last <= r->first) {
                far = j;
                break;
            }
            if (ranges[active[j]].last > ranges[active[far]].last)
                far = j;
        }
        int victim = active[far];
        if (ranges[victim].last > r->first) {
            spills++;
            if (ranges[victim].last <= r->last)
                continue;
            f->reg[victim] = 0;
            assigned--;
        }
        active[far] = slot_id;
        f->reg[slot_id] = far + 1;
        assigned++;
    }
    compact(f, ranges, n);
}
