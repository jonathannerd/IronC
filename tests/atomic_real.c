#include <stdatomic.h>
#include <string.h>
static _Atomic double value = 2.5;
static _Atomic(float) small;
static atomic_int integer = 10;
static atomic_ushort narrow = 65530;
static int lookups, arguments;
static _Atomic double *address(void) {
    lookups++;
    return &value;
}
static double factor(void) {
    arguments++;
    return 4;
}
int main(void) {
    if (!atomic_is_lock_free(&value) || atomic_load(&value) != 2.5)
        return 1;
    if ((*address() *= factor()) != 10 || lookups != 1 || arguments != 1)
        return 2;
    if (value++ != 10 || --value != 10 || (value /= 4) != 2.5)
        return 3;
    if (atomic_exchange(&value, -0.0) != 2.5)
        return 4;
    double expected = 0;
    if (atomic_compare_exchange_strong(&value, &expected, 3.25))
        return 5;
    unsigned long bits;
    memcpy(&bits, &expected, 8);
    if (bits != 0x8000000000000000UL || !atomic_compare_exchange_strong(&value, &expected, 3.25))
        return 6;
    if ((small += value) != 3.25f || (small *= 0.5) != 1.625f || small-- != 1.625f ||
        small != 0.625f)
        return 7;
    float f = 1.0f;
    if (atomic_compare_exchange_weak(&small, &f, 7.0f) || f != 0.625f)
        return 8;
    if ((integer *= 3) != 30 || (integer /= 2) != 15 || (integer %= 8) != 7 ||
        (integer <<= 3) != 56 || (integer >>= 2) != 14 || (integer += 0.75) != 14)
        return 9;
    if ((narrow *= 2) != 65524 || (narrow /= 4) != 16381)
        return 10;
    bits = 0x7ff8000000001234UL;
    memcpy(&expected, &bits, 8);
    atomic_store(&value, expected);
    if (!atomic_compare_exchange_strong(&value, &expected, 1.0) || value != 1.0)
        return 11;
    return 0;
}
