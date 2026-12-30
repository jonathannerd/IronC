_Alignas(16) unsigned char shared[65537];
_Alignas(16) unsigned char shared[65537];
int tentative;
int initialized = 0;
static int hidden;
_Thread_local int local;
int *alias = &tentative;
unsigned char *last = shared + 65536;
int main(void) {
    if ((unsigned long)shared % 16 || alias != &tentative || last != &shared[65536])
        return 1;
    if (shared[0] || *last || initialized || tentative || hidden || local)
        return 2;
    *last = 19;
    *alias = 23;
    return tentative + shared[65536];
}
