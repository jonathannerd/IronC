typedef struct {
    int *ptrs[3];
    int row[4];
    char tag[6];
    unsigned left : 5;
    signed right : 6;
} Entry;
static int n[4] = {2, 3, 5, 7};
static int *table[8192] = {[8191] = n + 2, [417] = n + 1, [0] = n, [417] = 0, [4] = n, [4] = n + 3};
#define VALUES                                                                                     \
    {.ptrs = {n, n + 1, n + 2},                                                                    \
     .row = {1, 2, 3, 4},                                                                          \
     .tag = "start",                                                                               \
     .left = 4,                                                                                    \
     .right = -9,                                                                                  \
     .row = {42},                                                                                  \
     .ptrs = {n + 3},                                                                              \
     .tag = "x",                                                                                   \
     .left = 17,                                                                                   \
     .row[3] = 2}
static Entry saved = VALUES;
union Mix {
    int *pointer;
    long word;
};
static union Mix mixed = {.pointer = n, .word = 44};
static int check(const Entry *entry) {
    return entry->ptrs[0] != n + 3 || entry->ptrs[1] || entry->ptrs[2] || entry->row[0] != 42 ||
           entry->row[1] || entry->row[2] || entry->row[3] != 2 || entry->tag[0] != 'x' ||
           entry->tag[1] || entry->tag[2] || entry->tag[4] || entry->left != 17 ||
           entry->right != -9;
}
union Choice {
    int *ref;
    struct {
        int a, b, c;
    } x, y;
};
union Outer {
    union Choice first;
    union Choice second;
};
#define SWITCH                                                                                     \
    {[0].first.x.a = 1,      [1].first.x.b = 2, [2].first.ref = n,                                 \
     [3].second.ref = n + 1, [0].first.y.c = 3, [1].first.x.c = 4,                                 \
     [2].first.y.c = 5,      [3].first.y.c = 6, [3].first.y.b = 7}
static union Outer choices[4] = SWITCH;
static int check_choices(union Outer *u) {
    return u[0].first.y.a || u[0].first.y.b || u[0].first.y.c != 3 || u[1].first.x.a ||
           u[1].first.x.b != 2 || u[1].first.x.c != 4 || u[2].first.y.a || u[2].first.y.b ||
           u[2].first.y.c != 5 || u[3].first.y.a || u[3].first.y.b != 7 || u[3].first.y.c != 6;
}
int main(void) {
    Entry automatic = VALUES;
    if (check(&saved) || check(&automatic))
        return 1;
    if (mixed.word != 44 || table[0] != n || table[4] != n + 3 || table[8191] != n + 2)
        return 2;
    for (int i = 1; i < 8191; i++)
        if (i != 4 && table[i] != 0)
            return 3;
    struct {
        Entry item[2];
    } wrapped = {.item[0] = VALUES, .item[1] = VALUES, .item[0] = {.row = {8}}};
    if (check(&wrapped.item[1]) || wrapped.item[0].row[0] != 8 || wrapped.item[0].ptrs[0] ||
        wrapped.item[0].row[3] || wrapped.item[0].left || wrapped.item[0].right)
        return 4;
    union Outer local[4] = SWITCH;
    if (check_choices(choices) || check_choices(local))
        return 5;
    struct {
        union Choice m;
    } reset = {.m.x.a = 8, .m = {.y.b = 2}, .m.y.c = 3};
    if (reset.m.y.a || reset.m.y.b != 2 || reset.m.y.c != 3)
        return 6;
    return 0;
}
