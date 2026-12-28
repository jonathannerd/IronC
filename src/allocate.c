#include "iron.h"

// Local linear scan. A live range that crosses a control-flow edge or
// call stays in its reserved home. Caller-saved scratch registers can
// therefore be used without changing the ABI or inserting save/restore.
typedef struct Range Range;
struct Range {
    int region, first, last, external;
};
int assigned, spills;
static void touch(Range *ranges, int id, int region, int pos, int memory) {
    if (!id)
        return;
    Range *r = &ranges[id / 8];
    if (!r->region)
        r->region = region;
    if (r->region != region || memory || !r->first)
        r->external = 1;
    r->last = pos;
}
void allocate_registers(Function *f) {
    int n = f->slots / 8 + 1;
    Range *ranges = alloc(n * sizeof(Range));
    f->reg = alloc(n * sizeof(int));
    int region = 0, pos = 0;
    for (Inst *i = f->first; i; i = i->next) {
        if (i->op == LABEL)
            region++;
        pos++;
        touch(ranges, i->x, region, pos, i->op == CALL);
        touch(ranges, i->y, region, pos, 0);
        for (int k = 0; k < i->argc; k++)
            touch(ranges, i->args[k], region, pos, 1);
        if (i->op == CALL)
            region++;
        if (i->dst) {
            Range *r = &ranges[i->dst / 8];
            if (r->first)
                r->external = 1;
            r->first = pos;
            r->region = region;
        }
    }
    int active[4] = {0};
    for (Inst *i = f->first; i; i = i->next) {
        if (!i->dst)
            continue;
        int slot_id = i->dst / 8;
        Range *r = &ranges[slot_id];
        if (r->external || !r->last)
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
}
