#include <string.h>

#define TEXT_I(...) #__VA_ARGS__
#define TEXT(...) TEXT_I(__VA_ARGS__)
#define CAT(a, b) a##b
#define INDIRECT(a) CAT(a, Z)
#define XYZ XY
#define X Y
#define Y(x) X + x
#define F(x) G
#define G(x) F(x)
#define ID(x) x
#define R1(x) R2(x)
#define R2(x) R1(x)
#define SELF SELF

#define CONST(x, y) ((x) + (y))
#define CONST( x,y )    ((x) /**/ +   (y))
#define SAME 20
#define SAME        20
#define EMPTY
#define EMPTY
#define CHANGE 13
#undef CHANGE
#define CHANGE 15
enum { Y = 7, XY = 10 };

int main(void) {
    // The call starts inside X's replacement but ends in the caller.
    if (X(35) != 42 || strcmp(TEXT(X(42)), "Y + 42"))
        return 1;
    if (strcmp(TEXT(F(1)(2)), "G") || strcmp(TEXT(F(3)(4)(5)(6)), "G(5)(6)"))
        return 2;
    // Only the left operand of ## carries XYZ's suppression.
    if (INDIRECT(XYZ) != 10 || strcmp(TEXT(INDIRECT(XYZ)), "XY"))
        return 3;
    if (strcmp(TEXT(ID(ID)(3)), "ID(3)") || strcmp(TEXT(SELF), "SELF"))
        return 4;
    if (strcmp(TEXT(R1(9)), "R1(9)") || strcmp(TEXT(R2(8)), "R2(8)"))
        return 5;
    if (CONST(SAME, CHANGE) != 35)
        return 6;
    return 0;
}
