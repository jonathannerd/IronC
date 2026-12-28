typedef unsigned int Word;
int main(void) {
    Word x = 0xffffffffu;
    if (x + 1u != 0u) return 1;
    if ((-1 < (int)1) == 0) return 2;
    if ((unsigned char)257 != 1) return 3;
    if (((x >> 31) ^ 1u) != 0u) return 4;
    if (sizeof(long) != 8 || sizeof(int *) != 8) return 5;
    if ((long)-7 + 10u != 3) return 6;
    {
        int Word = 5;
        if ((Word) * 6 != 30) return 7;
    }
    return 0;
}
