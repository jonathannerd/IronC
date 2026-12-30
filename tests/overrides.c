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
    return 0;
}
