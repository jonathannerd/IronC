#include "board.h"
#include "board.h"
static int bias(void) { return 7; }
int main(void) {
    Board b;
    b.marker = 'q';
    b.score = bias();
    int first = update(&b);
    if (first != 20 || visited != 1) return 1;
    if (update(&b) != 33 || visited != 2) return 2;
    if (b.marker != 'q' || sizeof(Board) != 8) return 3;
    return 0;
}
