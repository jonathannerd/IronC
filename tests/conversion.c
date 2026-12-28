#include <stdio.h>
static double d = 2;
int main(void) {
    int x = 7;
    x += 0.5;
    float y = 2;
    y += 0.5;
    unsigned int i = 4294967295u;
    i /= 2;
    printf("%.2f %d %.2f %u\n", d, x, y, i);
    return 0;
}
