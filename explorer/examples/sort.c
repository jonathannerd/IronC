int printf(const char *, ...);

void sort(int *a, int n) {
    for (int i = 1; i < n; ++i) {
        int x = a[i], j = i;
        while (j > 0 && a[j - 1] > x) {
            a[j] = a[j - 1];
            --j;
        }
        a[j] = x;
    }
}

int main(void) {
    int a[] = {9, 1, 7, 3, 2};
    sort(a, 5);
    for (int i = 0; i < 5; ++i)
        printf("%d%c", a[i], i == 4 ? '\n' : ' ');
    return 0;
}
