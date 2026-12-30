#include "iron.h"

static int dirty(int n, int tag) {
    unsigned char *p = alloc(n);
    if (((uintptr_t)p & 15) || p[0] || p[n - 1] || p[n / 2])
        return 1;
    memset(p, tag, n);
    return 0;
}

int main(void) {
    for (int pass = 0; pass < 3; pass++) {
        unsigned char *guard = alloc(17);
        if (*guard)
            return 1;
        memset(guard, 17, 17);
        ArenaMark outer;
        mark_arena(&outer);
        if (dirty(200, 3))
            return 2;
        ArenaMark inner;
        mark_arena(&inner);
        for (int i = 0; i < 512; ++i)
            if (dirty(16383 + i, 7))
                return 3;
        if (dirty(2100011, 9))
            return 4;
        rewind_arena(&inner);
        if (dirty(200, 1) || dirty(70000, 2))
            return 5;
        rewind_arena(&outer);
        if (dirty(400, 4))
            return 6;
        for (int i = 0; i < 17; ++i)
            if (guard[i] != 17)
                return 7;
        release_arena();
    }
    return 0;
}
