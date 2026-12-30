// The incoming value has type int. Convert nonzero values to one
// before the body uses the narrower parameter.
int truth(int);
int truth(i) _Bool i;
{
    return i;
}
int main(void) {
    return truth(4) != 1 || truth(-256) != 1 || truth(0) != 0;
}
