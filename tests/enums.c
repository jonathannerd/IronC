#include <stdarg.h>
enum Color { Black, White, Bright = 2147483647 };
enum Offset { Near = 1, Far = -7 };
enum Second { Other };
typedef enum Color Color;
typedef struct {
    Color c;
    enum Offset d;
    double weight;
} Pair;

_Static_assert(sizeof(Color) == 4 && _Alignof(Color) == 4, "enum layout");
_Static_assert(_Generic(Bright, int: 1, default: 0), "enumerators are int");
_Static_assert(_Generic((Color)0, unsigned: 1, default: 0), "nonnegative enum");
_Static_assert(_Generic((enum Offset)0, int: 1, default: 0), "signed enum");
_Static_assert(_Generic((Color *)0, enum Second *: 0, Color *: 1), "distinct tags");
_Static_assert(_Generic((const Color *)0, const enum Color *: 1), "qualified tag");
_Static_assert((Color)-1 > 0 && (enum Offset) - 1 < 0, "signedness");
_Static_assert((Color)-1 / 3 == 1431655765U, "unsigned division");

unsigned long widen(Color, enum Offset);
Color stack(int, int, int, int, int, int, Color, enum Offset);
Pair combine(Pair, ...);
#ifndef CALLER_ONLY
unsigned long widen(Color c, enum Offset d) {
    return (unsigned long)c + d;
}
Color stack(int a, int b, int c, int d, int e, int f, Color g, enum Offset h) {
    return (Color)(a + b + c + d + e + f + g + h);
}
Pair combine(Pair input, ...) {
    va_list ap;
    va_start(ap, input);
    input.c += va_arg(ap, unsigned);
    input.d += va_arg(ap, int);
    input.weight += va_arg(ap, double);
    va_end(ap);
    return input;
}
#endif
#ifndef CALLEE_ONLY
int main(void) {
    Color high = (Color)-1;
    if (widen(high, Far) != 4294967288UL)
        return 1;
    if ((unsigned long)stack(1, 2, 3, 4, 5, 6, (Color)0x80000000U, Far) != 2147483662UL)
        return 2;
    Pair p = {White, Near, 40.5};
    Pair q = combine(p, high, Far, 1.5);
    if (q.c != Black || q.d != -6 || q.weight != 42)
        return 3;
    switch (+high) {
    case 0xffffffffU:
        return 0;
    default:
        return 4;
    }
}
#endif
