static _Thread_local int current = 37;
static _Thread_local unsigned char scratch[4097];
static int update(int n) {
    static _Thread_local int calls;
    calls++;
    current += n;
    return current + calls;
}
int main(void) {
    if (current != 37 || scratch[4096] || update(2) != 40 || update(1) != 42)
        return 1;
    return 0;
}
