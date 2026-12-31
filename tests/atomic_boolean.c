#include <stdatomic.h>
#ifdef REPORT
#include <unistd.h>
#endif

#ifdef THREADED
// The Clang partner starts four simultaneous writers. Each successful
// toggle alternates the result, regardless of the order of the threads.
static atomic_bool parity;
static atomic_int true_count, evaluations;
static int rhs(void) {
    evaluations++;
    return 1;
}
void *increment(void *unused) {
    (void)unused;
    for (int i = 0; i < 6000; i++)
        if (parity ^= rhs())
            true_count++;
    return 0;
}
int check_results(void) {
    return parity || true_count != 12000 || evaluations != 24000;
}
#else
#ifdef PLAIN
typedef _Bool Flag;
#else
typedef volatile atomic_bool Flag;
#endif
static Flag flags[2];
static int addresses, values;
static Flag *target(void) {
    addresses++;
    return flags;
}
static int operand(void) {
    values++;
    return 2;
}

static int check(int row, int a, int b, unsigned char *results) {
    Flag x;
    int k = row * 12;
#define TRY(op, rhs, value)                                                                        \
    do {                                                                                           \
        x = a;                                                                                     \
        int got = (x op(rhs));                                                                     \
        if (got != ((value) != 0) || x != got)                                                     \
            return 1;                                                                              \
        results[k++] = got;                                                                        \
    } while (0)
    TRY(+=, b, a + b);
    TRY(-=, b, a - b);
    TRY(*=, b, a * b);
    TRY(/=, b ? b : 1, a / (b ? b : 1));
    TRY(%=, b ? b : 1, a % (b ? b : 1));
    TRY(&=, b, a & b);
    TRY(|=, b, a | b);
    TRY(^=, b, a ^ b);
    TRY(<<=, (unsigned)b % 8, a << ((unsigned)b % 8));
    TRY(>>=, (unsigned)b % 8, a >> ((unsigned)b % 8));
    TRY(+=, b / 2.0, a + b / 2.0);
    TRY(-=, b / 2.0, a - b / 2.0);
#undef TRY
    return 0;
}
int main(void) {
    unsigned char results[2 * 256 * 12];
    int row = 0;
    for (int a = 0; a < 2; a++)
        for (int b = -128; b < 128; b++)
            if (check(row++, a, b, results))
                return 1;
    if ((*target() += operand()) != 1 || addresses != 1 || values != 1 || flags[1])
        return 2;
    if (!flags[0]++ || !flags[0] || --flags[0] || flags[0])
        return 3;
    if (flags[0]-- || !flags[0] || !++flags[0] || !flags[0])
        return 4;
#ifndef PLAIN
    _Bool expected = 1;
    if (!atomic_compare_exchange_strong(flags, &expected, 0) || flags[0])
        return 5;
#endif
#ifdef REPORT
    if (write(1, results, sizeof results) != sizeof results)
        return 6;
#endif
    return 0;
}
#endif
