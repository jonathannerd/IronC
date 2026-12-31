// A function definition extends its parameter scope through the outermost
// compound statement. Nested function prototypes end at their declarators.
enum { Answer = 9, Nested = 7, Local = 12 };
typedef unsigned char Byte;

static int value(enum E{Answer = 42, Byte = 1} e, int a[Byte]) {
    enum E x = e;
    _Static_assert(Byte == 1, "enumerator hides typedef");
    return x == Answer ? a[0] + Answer : 0;
}
_Static_assert(Answer == 9 && sizeof(Byte) == 1, "restore file scope");

static int record(struct Pair { int first, second; } * p, int bias) {
    struct Pair local = {39, 2};
    if (!p)
        p = &local;
    return p->first + p->second + bias;
}

static int nested(int (*callback)(enum Inner{Nested = 99}), enum Outer{Local = 40} n) {
    _Static_assert(Nested == 7 && Local == 40, "only outer parameters");
    return !callback && n == Local;
}

static int local_tag(struct Forward *p) {
    struct Forward {
        int answer;
    };
    struct Forward x = {42};
    if (!p)
        p = &x;
    return p->answer;
}

struct Shared {
    int x;
};
static int inner(void) {
    struct Shared;
    struct Shared *p;
    struct Shared {
        int a, b;
    } pair = {40, 2};
    p = &pair;
    return p->a + p->b;
}
_Static_assert(sizeof(struct Shared) == sizeof(int), "outer tag preserved");

int main(void) {
    int data[] = {0};
    return value(42, data) != 42 || record(0, 1) != 42 || !nested(0, 40) || local_tag(0) != 42 ||
           inner() != 42 || Local != 12;
}
