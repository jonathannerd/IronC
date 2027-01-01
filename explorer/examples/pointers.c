int printf(const char *, ...);

int sum(const int *p, const int *end) {
    int result = 0;
    while (p != end)
        result += *p++;
    return result;
}

int main(void) {
    int a[] = {8, 13, 21};
    printf("sum = %d\n", sum(a, a + 3));
    return 0;
}
