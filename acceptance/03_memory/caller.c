int weighted(int, int, int, int, int, int, int, int);
int main(void) {
    int a = weighted(9, -3, 8, 5, 1, 6, 2, -4);
    int b = weighted(0, 0, 0, 0, 0, 0, 5, 11);
    if (a != 70) return 1;
    if (b != 123) return 2;
    return 0;
}
