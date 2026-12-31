#include <stdarg.h>

static int visits;
static int width(int n) {
    visits++;
    return n;
}
static int variadic(int n, ...) {
    va_list ap;
    va_start(ap, n);
    int value = (*va_arg(ap, int (*)[width(n)]))[n - 1];
    va_end(ap);
    return value;
}
static int check(int n, int m, void *p, void *pages) {
    int prior = visits;
    int answer = ((int (*)[width(n)])p)[1][1];
    if (answer != n + 1 || visits != prior + 1)
        return 1;
    if (sizeof *(int (*)[width(n)])p != sizeof(int) * n || visits != prior + 2)
        return 2;
    if (sizeof *(int (*)[width(m)][n])pages != sizeof(int) * n * m || visits != prior + 3)
        return 3;
    if (((int (*)[width(m)][n])pages)[1][1][1] != n * m + n + 1 || visits != prior + 4)
        return 4;
    int (*past)[n] = 2 + (int (*)[width(n)])p;
    if ((*past)[0] != 2 * n || visits != prior + 5)
        return 5;
    typedef int Row[width(n)];
    if (sizeof *(Row *)p != n * sizeof(int) || ((Row *)p)[1][1] != n + 1 || visits != prior + 6)
        return 6;
    if (n == 0 && ((int (*)[width(n)])p)[1][1])
        return 7;
    if ((n ? 42 : ((int (*)[width(n)])p)[1][1]) != 42 || visits != prior + 6)
        return 8;
    if (((int (*)[width(n)]){p})[1][1] != n + 1 || visits != prior + 7)
        return 9;
    if (variadic(n, (int (*)[n])p) != n - 1 || visits != prior + 8)
        return 10;
    for (int i = 0; i < 4; i++) {
        if (((int (*)[width(n)])p)[1][1] != n + 1 || visits != prior + 9 + i)
            return 11;
    }
    return 0;
}
int main(void) {
    for (int n = 2; n <= 15; n++) {
        int m = n + 3;
        int data[2][m][n];
        int i = 0;
        for (int x = 0; x < 2; x++)
            for (int y = 0; y < m; y++)
                for (int z = 0; z < n; z++)
                    data[x][y][z] = i++;
        int r = check(n, m, data[0], data);
        if (r)
            return r;
    }
    return visits == 168 ? 0 : 12;
}
