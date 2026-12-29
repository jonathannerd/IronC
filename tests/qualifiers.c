#include <stdatomic.h>

typedef int *IntPtr;
typedef int (*Function)(int);
typedef IntPtr restrict Restricted;
typedef restrict IntPtr Restricted;
struct Incomplete;
extern struct Incomplete *restrict future;

static int sum(IntPtr, int *);
static int sum(restrict IntPtr a, IntPtr const restrict b) {
    return *a + *b;
}
static int via_array(int out[restrict static 1], int in[static restrict 1]) {
    *out = *in + 2;
    return *out;
}
static int identity(int x) {
    return x;
}
int main(void) {
    int x = 20, y = 22;
    IntPtr a = &x;
    IntPtr restrict b = &y;
    if (sum(a, b) != 42)
        return 1;
    {
        Restricted entries[2] = {&x, &y};
        if (sum(entries[0], entries[1]) != 42)
            return 2;
    }
    if (via_array(&y, &x) != 22)
        return 3;
    Function proc = identity;
    Function *restrict ptr = &proc;
    if ((*ptr)(42) != 42)
        return 4;
    if (_Generic(b, IntPtr: 0, default: 1))
        return 5;
    if (_Generic(&b, Restricted *: 0, IntPtr *: 1))
        return 6;
    int *restrict *view = &a;
    if (**view != 20 || _Generic(1 ? &a : &b, Restricted *: 0, default: 1))
        return 7;
    volatile int v = 3;
    _Atomic int atom = 7;
    if (_Generic(&atom, volatile int *: 1, _Atomic int *: 0))
        return 8;
    if (_Generic(&v, volatile int *: 0, _Atomic int *: 1))
        return 9;
    volatile _Atomic int observed = 42;
    if (_Generic(&observed, _Atomic int *: 1, volatile _Atomic int *: 0))
        return 10;
    if (_Generic(&atom, _Atomic int *: 0, volatile _Atomic int *: 1))
        return 11;
    return 0;
}
