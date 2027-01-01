int printf(const char *, ...);
#define N 2

int main(void) {
    int a[N][N] = {{1, 2}, {3, 4}};
    int b[N][N] = {{2, 1}, {0, 2}};
    for (int i = 0; i < N; ++i) {
        for (int j = 0; j < N; ++j) {
            int dot = 0;
            for (int k = 0; k < N; ++k)
                dot += a[i][k] * b[k][j];
            printf("%d%c", dot, j ? '\n' : ' ');
        }
    }
    return 0;
}
