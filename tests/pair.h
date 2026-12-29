#ifndef PAIR_H
#define PAIR_H
#include <stdatomic.h>

typedef struct {
    unsigned long low, high;
} Pair;
typedef _Atomic(Pair) Shared;
_Static_assert(_Alignof(Shared) == 16 && sizeof(Shared) == 16, "CX16 layout");
extern Shared global_pair;
Pair replace(Shared *, Pair);
int attempt(Shared *, Pair *, Pair);
Pair read_pair(Shared *);
#endif
