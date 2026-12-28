#ifndef BOARD_H
#define BOARD_H
#define OFFSET(x) ((x) + 3)
typedef struct Board {
    char marker;
    int score;
} Board;
extern int visited;
int update(Board *b);
#endif
