static int tick(int x) {
    return x * 3 + 1;
}
int around(int x, int delta) {
    int a = x;
    for (int i = 0; i < 5; ++i) {
        x += delta;
        if (i & 1)
            x = tick(x);
    }
    return x + a;
}
int last(int a, int b, int c, int d, int e, int f, int g, signed char h) {
    h += g;
    return a + b + c + d + e + f + g + h;
}
int replace(int initial) {
    initial = 42;
    return initial;
}
int vol(volatile int x) {
    int y = x;
    x = y + 2;
    return x;
}
int atom(_Atomic int a) {
    int y = a;
    a = y + 2;
    return a;
}
static void bump(int *p) {
    *p += 2;
}
int escape(int x) {
    bump(&x);
    return x;
}
int modify(int *a, int n) {
    int sum = 0;
    while (n-- > 0)
        sum += *a++;
    return sum;
}
double real(double x, double y) {
    for (int n = 0; n < 3; n++)
        x += y;
    return x;
}
int main(void) {
    int data[4] = {20, 10, 7, 5};
    return around(1, 2) != 64 || last(1, 2, 3, 4, 5, 6, 7, -3) != 32 || replace(-1) != 42 ||
           vol(40) != 42 || atom(40) != 42 || escape(40) != 42 || modify(data, 4) != 42 ||
           real(1.5, 13.5) != 42;
}
