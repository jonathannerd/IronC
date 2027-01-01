int printf(const char *, ...);

unsigned factorial(unsigned n) {
    if (n < 2)
        return 1;
    return n * factorial(n - 1);
}

int main(void) {
    printf("7! = %u\n", factorial(7));
    return 0;
}
