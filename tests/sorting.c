#include <stdlib.h>
#include <limits.h>

typedef struct {
    unsigned char key, id, check;
} Item;
static Item slots[67];
static int calls;
static int by_key(const void *a, const void *b) {
    const Item *x = a, *y = b;
    ++calls;
    return x->key - y->key;
}
static int find_key(const void *a, const void *b) {
    const int *key = a;
    const Item *x = b;
    ++calls;
    return *key - x->key;
}
static int descending(const void *a, const void *b) {
    long x = *(const long *)a, y = *(const long *)b;
    return (x < y) - (x > y);
}
int main(void) {
    long values[] = {0, LONG_MIN, 1, LONG_MAX, -1};
    qsort(values, 5, sizeof(long), descending);
    if (values[0] != LONG_MAX || values[1] != 1 || values[2] != 0 || values[3] != -1 ||
        values[4] != LONG_MIN)
        return 1;
    Item *a = slots + 1;
    for (int n = 0; n <= 65; ++n) {
        int seen[65] = {0}, keys[19] = {0};
        for (int j = 0; j < n; ++j) {
            int k = ((n * 17 + j * j + 5 * j) % 19);
            a[j].key = k;
            a[j].id = j;
            a[j].check = k ^ j;
            keys[k]++;
        }
        slots[0].key = a[n].key = 251;
        calls = 0;
        qsort(a, n, sizeof(Item), by_key);
        if ((n == 0 && calls) || a[n].key != 251 || slots[0].key != 251)
            return 2;
        for (int j = 0; j < n; ++j) {
            if ((j && a[j].key < a[j - 1].key) || a[j].id >= n || seen[a[j].id]++ ||
                a[j].check != (a[j].id ^ a[j].key))
                return 3;
        }
        for (int k = -1; k <= 19; ++k) {
            calls = 0;
            Item *p = bsearch(&k, a, n, sizeof(Item), find_key);
            if ((!n && calls) || calls > 7)
                return 4;
            if ((k >= 0 && k < 19 && keys[k]) ? (!p || p->key != k) : !!p)
                return 5;
        }
    }
    return 0;
}
