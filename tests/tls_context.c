// A freestanding process can switch FS without involving a host thread library.
// This tests the same machine code against two independent TLS blocks.
void *thread_pointer(void);
int select_context(void *);
static _Thread_local long live;
static int common;
static int visit(long expected, int total) {
    static _Thread_local int n;
    if (n != expected || live != 7 * expected || common != total)
        return 0;
    n++;
    live += 7;
    common++;
    return 1;
}
int main(void) {
    _Alignas(16) struct {
        unsigned char storage[128];
        void *self;
    } other = {0};
    other.self = &other.self;
    void *original = thread_pointer();
    if (!visit(0, 0) || !visit(1, 1))
        return 1;
    if (select_context(other.self) || thread_pointer() != other.self || !visit(0, 2))
        return 2;
    if (select_context(original) || !visit(2, 3))
        return 3;
    if (select_context(other.self) || !visit(1, 4))
        return 4;
    if (select_context(original) || !visit(3, 5))
        return 5;
    return 0;
}
