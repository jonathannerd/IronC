int calculate(int x) {
    int a = 10 * 20;
    int b = x + 0;
    if (0) return 999;
    return a + b;
}
int main(void) {
    if (calculate(-11) != 189) return 1;
    return calculate(17);
}
