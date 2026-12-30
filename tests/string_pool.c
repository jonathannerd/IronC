inline const char *first(void) {
    return "same";
}
const char *a[] = {"same",
                   "sa"
                   "me",
                   u8"same",
                   "x\0a",
                   "x\0b",
                   "x\0a",
                   "",
                   "",
                   "x",
                   "x\0",
                   "Aa",
                   "BB"};
const unsigned short *b[] = {u"same", u"same", u"x\0b", u"x\0a"};
const unsigned *c[] = {U"same", U"same"};
const int *d[] = {L"same", L"same"};
static char one[] = "same", two[] = "same";
int main(void) {
    one[0] = 'z';
    return a[0][0] != 's' || a[1][1] != 'a' || a[2][3] != 'e' || a[3][2] != 'a' || a[4][2] != 'b' ||
           a[5][2] != 'a' || a[6][0] || a[7][0] || a[8][0] != 'x' || a[9][2] || a[10][0] != 'A' ||
           a[11][0] != 'B' || b[0][1] != 'a' || b[1][2] != 'm' || b[2][2] != 'b' ||
           b[3][2] != 'a' || c[0][3] != 'e' || c[1][2] != 'm' || d[0][1] != 'a' || d[1][2] != 'm' ||
           two[0] != 's';
}
