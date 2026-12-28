int main(void) {
    int x = 4;
    int y = 5;
    {
        int x = 20;
        y = y + x;
    }
    return x * y;
}
