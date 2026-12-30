// C17 identifier-list definitions. Prototypes use the types seen at
// the call site, while the function body sees the declared objects.
typedef struct {
    double x;
    int n;
} Pair;
int adjust(int, int, double, int, int, int, int, int, int);
double packed(double, double, double, double, double, double, double, double, double);
int grid(int, int (*)[3], int (*)(int));
Pair change(Pair, double, int);
#ifndef CALLER_ONLY
int adjust(a, b, c, d, e, f, g, h, i)
unsigned char a;
register signed char b;
float c;
unsigned short h;
int d, f;
_Bool i;
int e, g;
{
    if (sizeof a != 1 || sizeof b != 1 || sizeof c != 4 || sizeof h != 2 || sizeof i != 1)
        return -1;
    unsigned char *n = &a;
    float *value = &c;
    return *n + b + (int)(*value * 4) + d + e + f + g + h + i;
}
double packed(a, b, c, d, e, f, g, h, i)
float i;
float a, b, c, d, e, f, g, h;
{
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i;
}
int grid(n, rows, apply)
int n;
int rows[static n][3];
int apply(int);
{
    return apply(rows[n - 1][2]);
}
Pair change(pair, delta, k)
short k;
Pair pair;
float delta;
{
    pair.x += delta;
    pair.n += k;
    return pair;
}
#endif

#ifndef CALLEE_ONLY
static int twice(x)
int x;
{
    return x * 2;
}
static int no_prototype(a, n, scale)
unsigned short n;
int a[n][n];
float scale;
{
    return (int)(scale * a[n - 1][n - 1]);
}
int main(void) {
    if (adjust(212, -11, 1.25, 3, 4, 5, 6, 65000, 1) != 65225)
        return 1;
    if (packed(1, 2, 3, 4, 5, 6, 7, 8, 9) != 285)
        return 2;
    int rows[2][3] = {{1, 2, 3}, {4, 5, 21}};
    if (grid(2, rows, twice) != 42)
        return 3;
    int square[2][2] = {{0, 1}, {2, 28}};
    if (no_prototype(square, 2, 1.5f) != 42)
        return 4;
    Pair input = {1.25, 44};
    Pair made = change(input, 0.5, -2);
    if (made.x != 1.75 || made.n != 42 || input.n != 44)
        return 5;
    if (change(input, 16777217.0, 0).x != 16777217.25)
        return 6;
    if (adjust(468, -11, 1.25, 3, 4, 5, 6, 130536, 1) != 65225)
        return 7;
    return 0;
}
#endif
