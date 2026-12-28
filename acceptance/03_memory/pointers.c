void swap(int *a, int *b) {
    int t = *a;
    *a = *b;
    *b = t;
}
int main(void) {
    int a[5];
    for (int i = 0; i < 5; i = i + 1) a[i] = 3 * i;
    int *p = a + 1;
    swap(p, &a[4]);
    if (p[3] != 3 || a[1] != 12) return 1;
    if (a + 4 - p != 3) return 2;
    return 0;
}
