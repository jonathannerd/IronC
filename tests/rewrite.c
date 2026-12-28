// Independently check optimized arithmetic and dataflow at every byte pair.
// Arithmetic is unsigned modulo 2^32. Output is checked with Python integers.
#include <stdio.h>
static unsigned fold(unsigned x, unsigned y) {
    unsigned v = ((x + 0) * 1) ^ (y | 0);
    if (x & 4) v += 19 * 7; else v += 7 * 19;
    if (0) v += 91;
    for (unsigned i = 0; i < 4; i++) {
        unsigned t = x;
        x = y;
        y = t;
        v = v * 31U + (x * 17U + y);
    }
    return (v ^ (y * 13U)) + ((y * 13U) << 8);
}
int main(void) {
    unsigned data[256];
    for (unsigned i = 0; i < 256; i++) {
        for (unsigned j = 0; j < 256; j++)
            data[j] = fold(i, j);
        if (fwrite(data, sizeof(unsigned), 256, stdout) != 256)
            return 1;
    }
    return 0;
}
