#include <stdio.h>

// A set bit marks an occupied column or a diagonal crossing this row.
static unsigned place(unsigned board, unsigned cols, unsigned left, unsigned right) {
    if (cols == board)
        return 1;
    unsigned choices = board & ~(cols | left | right);
    unsigned total = 0;
    while (choices) {
        unsigned bit = choices & -choices;
        choices ^= bit;
        total += place(board, cols | bit, (left | bit) << 1, (right | bit) >> 1);
    }
    return total;
}

static void decimal(unsigned n) {
    if (n >= 10)
        decimal(n / 10);
    putchar('0' + n % 10);
}

int main(void) {
    for (unsigned n = 1; n <= 8; ++n) {
        if (n != 1)
            putchar(' ');
        decimal(place((1u << n) - 1, 0, 0, 0));
    }
    putchar('\n');
    return 0;
}
