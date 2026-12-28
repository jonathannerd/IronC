typedef struct { double x; int y; } Pair;
static Pair adjust(Pair a, double k) {
    a.x *= k;
    a.y += 2;
    return a;
}
int main(void) {
    Pair p = { 1.5, 4 };
    Pair q = adjust(p, 2.0);
    if (q.x != 3.0 || q.y != 6) return 1;
    return 0;
}
