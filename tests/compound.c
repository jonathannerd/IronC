struct Word {
    char name[6];
    int count;
};
struct Phrase {
    struct Word first;
    struct Word second;
};
static struct Phrase dictionary[] = {"a",
                                     1,
                                     "b"
                                     "c",
                                     2,
                                     "cat",
                                     3,
                                     "dog",
                                     3};
struct Wide {
    unsigned short name[5];
    int id;
};
static struct Wide wide[] = {u"ab", 8, u"xyz", 9};
_Static_assert(sizeof(int[]){[3] = 12, 34} == 5 * sizeof(int), "deduced length");
_Static_assert(sizeof(struct Word){"alpha", 5}.name == 6, "member array");
static int calls;
static int next(void) {
    return ++calls;
}
int main(void) {
    if (sizeof(int[]){next(), 0, next()} != 3 * sizeof(int) || calls)
        return 1;
    if (sizeof(struct Word[]){{"x", 1}}[next()].count != sizeof(int) || calls)
        return 2;
    struct Phrase local[2] = {"one", 3, "two", 3, "three", 5, "four", 4};
    if (local[1].first.name[4] != 'e' || local[0].second.count != 3 ||
        dictionary[0].second.name[1] != 'c' || dictionary[1].first.count != 3)
        return 3;
    if (wide[0].name[1] != 'b' || wide[1].name[2] != 'z' || wide[1].id != 9)
        return 4;
    struct {
        char *s;
        int len;
    } names[] = {"hello", 5, "abc", 3};
    if (names[1].s[2] != 'c' || names[1].len != 3)
        return 5;
    struct Word v[] = {"x"[0] ? (struct Word){"yes", 3} : (struct Word){"no", 2}};
    if (v[0].count != 3)
        return 6;
    return 0;
}
