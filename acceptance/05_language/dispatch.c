typedef int (*Op)(int);
typedef struct Entry { int tag; Op fn; } Entry;
static int square(int x) { return x * x; }
static int step(int x) { return x + 1; }
static const Entry ops[] = { {2, square}, {.fn = step, .tag = 3} };
int main(void) {
    int v = 6;
    for (unsigned i = 0; i < sizeof ops / sizeof ops[0]; ++i) {
        v = ops[i].fn(v) + ops[i].tag;
    }
    return v;
}
