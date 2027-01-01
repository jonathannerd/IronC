int printf(const char *, ...);

typedef struct { double x, y; } Point;

Point move(Point p, double dx) {
    p.x += dx;
    return p;
}

int main(void) {
    Point p = {.x = 2.5, .y = 4};
    Point q = move(p, 1.25);
    printf("(%.2f, %.2f)\n", q.x, q.y);
    return 0;
}
