/* Each row holds the column of one queen. No library or headers required. */
int search(int *col, int row, int n) {
    if (row == n) return 1;
    int count = 0;
    for (int x = 0; x < n; x = x + 1) {
        int k = 0;
        while (k < row) {
            int dx = col[k] - x;
            if (dx == 0 || dx == row - k || dx == k - row) break;
            k = k + 1;
        }
        if (k == row) {
            col[row] = x;
            count = count + search(col, row + 1, n);
        }
    }
    return count;
}
int main(void) {
    int col[8];
    if (search(col, 0, 1) != 1) return 201;
    if (search(col, 0, 2) != 0) return 202;
    if (search(col, 0, 3) != 0) return 203;
    if (search(col, 0, 4) != 2) return 204;
    if (search(col, 0, 5) != 10) return 205;
    if (search(col, 0, 6) != 4) return 206;
    if (search(col, 0, 7) != 40) return 207;
    return search(col, 0, 8);
}
