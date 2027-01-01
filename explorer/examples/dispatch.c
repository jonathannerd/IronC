int printf(const char *, ...);

typedef int (*Op)(int, int);
int add(int a, int b) { return a + b; }
int mul(int a, int b) { return a * b; }

int apply(Op fn, int x) {
    return fn(x, 6);
}

int main(void) {
    Op table[] = {add, mul};
    for (int i = 0; i < 2; ++i)
        printf("%d\n", apply(table[i], 7));
    return 0;
}
