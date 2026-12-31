// Two disjoint cycles with a shared consumer of a value that is overwritten.
static int rotate(int n, int p, int q, int r, int s, int t) {
    int a = p, b = q, c = r, d = s, e = t, f = 0;
    while (n-- > 0) {
        f = a;
        int tmp = a;
        a = b;
        b = tmp;
        tmp = c;
        c = d;
        d = e;
        e = tmp;
    }
    return a + 10 * b + 100 * c + 1000 * d + 10000 * e + 100000 * f;
}

// The branch that leaves the loop still needs the values from before the swap.
static int mixed(int n, double x, double y, int *p, int *q) {
    double a = x, b = y;
    int *s = p, *t = q;
    for (;;) {
        double old = a;
        int *last = s;
        a = b;
        b = old;
        s = t;
        t = last;
        if (--n)
            continue;
        return (int)(old * 2 + a * 8) + *last * 100 + *s * 1000;
    }
}

static unsigned long long wide(int n, unsigned long long p, unsigned long long q) {
    unsigned long long a = p, b = q;
again:
    if (n-- > 0) {
        unsigned long long t = a;
        a = b;
        b = t;
        goto again;
    }
    return a - b;
}

int main(void) {
    const int expected[] = {54321, 135412, 243521, 154312, 235421, 143512, 254321};
    int x = 3, y = 7;
    for (int i = 0; i <= 6; ++i) {
        if (rotate(i, 1, 2, 3, 4, 5) != expected[i])
            return 1 + i;
        if (mixed(i + 1, 1.5, 2.5, &x, &y) != (i % 2 ? 3717 : 7323))
            return 10 + i;
        if (wide(i, 0xffff000000000004ULL, 3) !=
            (i % 2 ? 0x0000ffffffffffffULL : 0xffff000000000001ULL))
            return 20 + i;
    }
    return 0;
}
