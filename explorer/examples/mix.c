int printf(const char *, ...);
unsigned mix(unsigned x) {
    unsigned y = x * 33u;
    if (1) return (y ^ 17u) + 7u;
    return 0;
}
int main(void) {
    printf("%u\n", mix(5));
    return 0;
}
