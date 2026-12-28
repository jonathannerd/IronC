#define INC(x) ((x) + 1)
#define TWICE(f, n) f(f(n))
#define JOIN0(a,b) a ## b
#define JOIN(a,b) JOIN0(a,b)
#define NUMBER 4
#define STR0(x) #x
#define STR(x) STR0(x)
#if defined(NUMBER) && NUMBER == 4
int main(void) {
    int JOIN(answer, NUMBER) = TWICE(INC, 40);
    if (STR(NUMBER)[0] != '4') return 1;
    return answer4;
}
#else
#error unexpected branch
#endif
