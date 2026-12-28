int main(void) {
    if (2 + 3 * 4 != 14) return 1;
    if ((2 + 3) * 4 != 20) return 2;
    if (-17 / 5 != -3) return 3;
    if (-17 % 5 != -2) return 4;
    if (16 - 4 - 3 != 9) return 5;
    if (!(0 < 7 && 7 >= 7)) return 6;
    return 0;
}
