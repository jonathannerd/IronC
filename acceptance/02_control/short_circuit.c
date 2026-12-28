int main(void) {
    int x = 0;
    int f = 0;
    if (f && (x = 1)) return 1;
    if (!f || (x = 2)) x = x + 5;
    if (x != 5) return 2;
    if (x && (x = x + 2)) return x;
    return 3;
}
