// A static object can hold a pointer with a runtime stride. The bound is
// evaluated at block entry even though the pointer itself persists.
static int calls;
static int extent(int n) {
    calls++;
    return n;
}
static int visit(int n, int expected) {
    static int (*saved)[extent(n)] = 0;
    typedef int Row[n];
    static Row *rows[2];
    int data[2][n];
    int old = n;
    n++;
    if (saved || rows[0] || rows[1] || calls != expected)
        return 1;
    saved = data;
    rows[0] = saved;
    rows[1] = saved + 1;
    (*rows[1])[old - 1] = 42;
    if (sizeof *saved != old * sizeof(int) || rows[1] != &data[1] || data[1][old - 1] != 42 ||
        calls != expected)
        return 2;
    saved = rows[0] = rows[1] = 0;
    return 0;
}
static int keep(int width, int set) {
    static int backing[5];
    static int (*slot)[width];
    if (set) {
        slot = &backing;
        (*slot)[4] = 42;
        return 0;
    }
    return slot != &backing || (*slot)[width - 1] != 42;
}
int main(void) {
    if (visit(3, 1) || visit(11, 2) || visit(7, 3))
        return 1;
    return keep(5, 1) || keep(5, 0);
}
