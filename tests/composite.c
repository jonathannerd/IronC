typedef int Row[];
static int data[3] = {10, 12, 20};
extern Row *p;
extern int (*p)[3];
Row *p = &data;
extern int (*(*q)[2])[];
extern int (*(*q)[])[3];
int (*(*q)[])[];

_Static_assert(sizeof *p == 12, "bound from earlier declaration");
_Static_assert(sizeof *q == 2 * sizeof(void *), "first bound retained");
_Static_assert(sizeof *(*q)[1] == 12, "second bound retained");

static int total(Row *);
static int total(int (*r)[3]) {
    return sizeof *r + (*r)[0] + (*r)[2];
}

static int apply(int (*)(int), Row *);
static int apply(int (*f)(int), int (*a)[3]) {
    return f((*a)[0]) + (*a)[1] + (int)sizeof *a;
}

static int twice(int n) {
    return 2 * n;
}

static int conditional(int n, Row *unknown, int (*known)[3]) {
    return sizeof *(n ? unknown : known) + sizeof *(n ? known : unknown);
}

extern int cells[];
static int local_bound(void) {
    extern int cells[3];
    return sizeof cells;
}
int cells[] = {10, 12, 20};

static int from_scope(void) {
    extern int (*p)[];
    return sizeof *p;
}

int main(void) {
    Row a = {1, 2}, b = {1, 2, 3, 4};
    return sizeof a != 8 || sizeof b != 16 || total(&data) != 42 || conditional(0, p, p) != 24 ||
           apply(twice, &data) != 44 || local_bound() != 12 || from_scope() != 12;
}
