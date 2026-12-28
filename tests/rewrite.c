// Independently check optimized arithmetic and dataflow at every byte pair.
// Check 32-bit and 64-bit arithmetic against an independent Python model.
#include <stdio.h>
static unsigned fold(unsigned x, unsigned y) {
    unsigned v = ((x + 0) * 1) ^ (y | 0);
    if (x & 4)
        v += 19 * 7;
    else
        v += 7 * 19;
    if (0)
        v += 91;
    for (unsigned i = 0; i < 4; i++) {
        unsigned t = x;
        x = y;
        y = t;
        v = v * 31U + (x * 17U + y);
    }
    return (v ^ (y * 13U)) + ((y * 13U) << 8);
}
// Values span the signed boundary, and shared constants must keep their value.
static unsigned long powers(unsigned long x, unsigned long y) {
    unsigned long m = 1UL << 63;
    unsigned long q = x / m;
    unsigned long r = x % m;
    return (q + r) ^ (x / 256UL) ^ (y % 256UL) ^ (32UL * x) ^ ((unsigned)x / 0x80000000U) ^
           ((unsigned)y % 0x80000000U);
}
static unsigned long check(unsigned x, unsigned y) {
    unsigned long a = ((unsigned long)fold(x, y) << 32) | fold(y, x);
    unsigned long b = ((unsigned long)fold(x ^ 170, y) << 32) | fold(y, x ^ 85);
    long s = (long)x - 128;
    long t = (long)y - 128;
    return powers(a, b) ^ (unsigned long)(s / 8 + t % 16 + s * 64);
}
int main(void) {
    unsigned long data[256];
    for (unsigned i = 0; i < 256; i++) {
        for (unsigned j = 0; j < 256; j++)
            data[j] = check(i, j);
        if (fwrite(data, sizeof(unsigned long), 256, stdout) != 256)
            return 1;
    }
    return 0;
}
