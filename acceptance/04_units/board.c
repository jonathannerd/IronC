#include "board.h"
int visited;
static int bias(void) { return 5; }
int update(Board *b) {
    visited++;
    b->score += OFFSET(2 * bias());
    return b->score;
}
