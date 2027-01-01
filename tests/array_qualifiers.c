#include <stdatomic.h>

// Use the equivalent pointer spelling with compilers that discard
// _Atomic during array parameter adjustment.
typedef _Atomic int Atomic;
typedef _Atomic Atomic Repeated;
static Repeated state = 1;

static int pair(int *_Atomic);
#ifdef EXPLICIT_POINTER
static int pair(int *volatile _Atomic a) {
#else
static int pair(int a[volatile _Atomic static 2]) {
#endif
    _Static_assert(_Generic(&a, int *volatile _Atomic *: 1, default: 0), "adjusted pointer");
#if defined(EXPLICIT_POINTER) && defined(__GNUC__) && !defined(__clang__)
    // GCC's fetch-add builtin counts bytes. Postfix ++ advances an element.
    int *first = a++;
#else
    int *first = atomic_fetch_add(&a, 1);
#endif
    int *second = atomic_load(&a);
    if (second != first + 1)
        return 1;
    if (!atomic_compare_exchange_strong(&a, &second, first))
        return 2;
    return *a + *second;
}

#ifdef EXPLICIT_POINTER
static int row(int width, int (*_Atomic a)[width]) {
#else
static int row(int width, int a[static _Atomic 2][width]) {
#endif
    int (*first)[width] = a++;
    return first[0][width - 1] + a[0][0];
}

#ifdef EXPLICIT_POINTER
static int read_first(int *const _Atomic a) {
#else
static int read_first(int a[const _Atomic]) {
#endif
    return *atomic_load(&a);
}

static int elements(_Atomic int a[static 1]) {
    _Static_assert(_Generic(&a, _Atomic int **: 1, default: 0), "atomic elements");
    return atomic_fetch_add(a, 1);
}

int main(void) {
    int v[2] = {20, 22};
    int matrix[2][3] = {{0, 0, 40}, {2, 0, 0}};
    if (pair(v) != 42 || read_first(v) != 20)
        return 1;
    if (row(3, matrix) != 42)
        return 2;
    if (elements(&state) != 1 || state != 2)
        return 3;
    return 0;
}
