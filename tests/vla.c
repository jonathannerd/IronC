// Dynamic array extents, call alignment, fallthrough and non-local exits.
#include <stddef.h>
#include <stdint.h>

static int evaluations;
static int once(int n) {
    evaluations++;
    return n;
}
static long weighted(int a, int b, int c, int d, int e, int f, int g, int h) {
    return a + b + c + d + e + f + g * 2 + h * 3;
}
static int matrix(int rows, int cols) {
    int a[once(rows)][once(cols)];
    int original = cols;
    cols++;
    if (evaluations != 2 || sizeof a != 4UL * rows * original || sizeof a[0] != 4UL * original)
        return 1;
    if ((uintptr_t)a % 16 || &a[rows - 1] - a != rows - 1 || (&a + 1) - &a != 1)
        return 2;
    for (int i = 0; i < rows; i++)
        for (int j = 0; j < original; j++)
            a[i][j] = 10 * i + j;
    long value = weighted(1, 2, 3, 4, 5, 6, a[1][2], a[2][1]);
    return value != 108;
}
static int again(int n) {
    int total = 0;
    for (int i = 0; i < 4096; i++) {
        volatile int buf[n];
        buf[n - 1] = 1;
        if (i % 2)
            continue;
        {
            int b[n + 1];
            b[n] = buf[n - 1];
            if (i == 4094)
                break;
            total += b[n];
        }
    }
    return total;
}
static int backward(int n) {
    int i = 0;
begin:
    if (i == 1024)
        return i;
    volatile int a[n];
    a[0] = i + 1;
    i = a[0];
    goto begin;
}
static int escapes(int n) {
    int a[n];
    a[0] = 3;
    for (int i = 0; i < 4; i++) {
        int b[n + 2];
        b[0] = a[0];
        switch (i) {
        case 0: {
            int x[n];
            x[0] = 4;
            a[0] += x[0];
            break;
        }
        case 1: {
            int y[n];
            y[0] = 9;
            a[0] += y[0];
            continue;
        }
        default: {
            int z[n];
            z[0] = b[0];
            a[0] += z[0];
            goto done;
        }
        }
    }
done:
    return a[0];
}
static int header(int n) {
    int result = 0;
    for (int a[n], i = 0; i < n; i++) {
        a[i] = i + 1;
        if (i == 0)
            continue;
        result += a[i];
    }
    return result;
}
int main(void) {
    if (matrix(7, 5))
        return 1;
    if (again(2048) != 2047)
        return 2;
    if (backward(4096) != 1024)
        return 3;
    if (escapes(13) != 32)
        return 4;
    if (header(9) != 44)
        return 5;
    return 0;
}
