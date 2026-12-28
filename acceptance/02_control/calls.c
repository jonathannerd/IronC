int fib(int n) {
    if (n < 2) return n;
    return fib(n - 1) + fib(n - 2);
}
int combine(int a, int b) { return 3 * a - b; }
int main(void) {
    return combine(fib(10), fib(8));
}
