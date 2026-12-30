struct Point {
    int x, y;
};
struct Line {
    struct Point p[2];
    struct {
        int first;
        union {
            int word;
            struct {
                int a, b;
            };
        };
        int last;
    };
    int end;
};
#define LINE {.p[0].y = 2, {3, 4}, .first = 5, .a = 6, 7, 8, 9}
static struct Line table[] = {[1].p[1].x = 4, 5, 6, [1].b = 7, 8, 9, LINE};
static int read_line(const struct Line *line) {
    return line->p[0].x || line->p[0].y != 2 || line->p[1].x != 3 || line->p[1].y != 4 ||
           line->first != 5 || line->a != 6 || line->b != 7 || line->last != 8 || line->end != 9;
}
int main(void) {
    struct Line line = LINE;
    if (sizeof(table) != 3 * sizeof(line) || read_line(&line) || read_line(&table[2]))
        return 1;
    if (table[1].p[1].x != 4 || table[1].p[1].y != 5 || table[1].first != 6 || table[1].a ||
        table[1].b != 7 || table[1].last != 8 || table[1].end != 9)
        return 2;
    int m[][2][3] = {[1][0][1] = 1, 2, 3, 4, 5, 6, 7, [0][1][0] = 8, 9, 10};
    if (sizeof(m) != 18 * sizeof(int) || m[1][0][0] || m[2][0][1] != 7 || m[2][0][2])
        return 3;
    for (int i = 0; i < 10; i++) {
        int k = i < 7 ? i + 7 : i - 4;
        if (m[k / 6][k / 3 % 2][k % 3] != i + 1)
            return 4;
    }
    struct Point point = {3, 4};
    struct Line copy = {.p[0].y = 2, point, .first = 5, .a = 6, 7, 8, 9};
    if (read_line(&copy))
        return 5;
    return 0;
}
