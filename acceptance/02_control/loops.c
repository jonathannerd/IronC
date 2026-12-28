int main(void) {
    int total = 0;
    for (int i = 1; i <= 5; i = i + 1) {
        int j = 0;
        while (j < 6) {
            j = j + 1;
            if (j == 2) continue;
            if (j == 5) break;
            total = total + i * j;
        }
    }
    return total;
}
