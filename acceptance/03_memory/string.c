int puts(const char *s);
int main(void) {
    const char *s = "IronC";
    if (s[0] != 'I' || s[5] != 0) return 1;
    puts(s);
    return 0;
}
