#include <math.h>
#include <string.h>
#include <stdint.h>

double fabs(double x) {
    uint64_t bits;
    memcpy(&bits, &x, 8);
    bits &= 0x7fffffffffffffffUL;
    memcpy(&x, &bits, 8);
    return x;
}
