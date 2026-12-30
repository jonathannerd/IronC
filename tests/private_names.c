// Legal identifiers that used to collide with compiler-generated names.
int L1 = 1, L2 = 2, L3 = 3, L4 = 4, L5 = 5, L6 = 6, L7 = 7, L8 = 8;
char Lstr1[] = "abc";
int Lstatic2 = 12;
const char *Lfunc3 = "main";
int main(void) {
    static int offset = 30;
    const char *name = __func__;
    if (name[0] != Lfunc3[0] || Lstr1[2] != 'c')
        return 1;
    if (L1 + L2 + L3 + L4 + L5 + L6 + L7 + L8 != 36)
        return 2;
    return offset + Lstatic2;
}
