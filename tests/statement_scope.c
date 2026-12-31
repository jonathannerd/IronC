enum { Count = 42, Choice = 42, InBranch = 42, InBody = 42 };
typedef int Index;
static int conditional(int flag) {
    int x = 0;
    if (sizeof(enum {Count = 1}) && flag)
        x = Count + (int)sizeof(enum {InBranch = 2});
    else
        x = Count + InBranch;
    return x + Count + InBranch;
}
static int selection(void) {
    int value = 0;
    switch (sizeof(enum {Choice = 3})) {
    case 4:
        value = Choice;
        break;
    default:
        return 0;
    }
    return value + Choice;
}
static int loops(void) {
    int sum = 0;
    for (register int i = 0; i < 3; ++i)
        sum += i;
    for (auto int i = 1; i < 3; ++i)
        sum += i;
    for (_Alignas(8) int j = 0; j < 2; ++j)
        sum += j;
    for (int Index = 0; Index < 2; Index++)
        sum += Index;
    Index restored = 3;
    do
        sum += (int)sizeof(enum {InBody = 1});
    while (InBody != 42);
    return sum + restored;
}
int main(void) {
    if (conditional(1) != 89 || conditional(0) != 127)
        return 1;
    if (selection() != 45 || loops() != 15)
        return 2;
    return 0;
}
