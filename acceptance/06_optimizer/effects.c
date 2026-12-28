static int calls;
static int touch(int *a) {
    ++calls;
    *a += 3;
    return *a;
}
static int test(int *p, int *q) {
    int before = *p;
    int ignored = touch(q);
    (void)ignored;
    if (0 && touch(p)) return 1;
    return *p - before;
}
int main(void) {
    int x = 4;
    int y = 8;
    if (test(&x, &x) != 3) return 1;
    if (test(&x, &y) != 0) return 2;
    if (calls != 2 || x != 7 || y != 11) return 3;
    return 0;
}
