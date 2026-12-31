#include <stdint.h>

static int data[] = {11, 31, 42};
extern int missing;
static int other[] = {1, 2, 3};
static int *from_byte = (int *)(unsigned char)256;
static void *from_short = (void *)(unsigned short)65536;
static int *from_double = (int *)(int)0.5;
static int *from_extended = (int *)(unsigned long)0.875L;
static int *from_uint = (int *)(uintptr_t)(unsigned int)0x100000000UL;
static int *from_sum = (int *)(unsigned long)(0xffffffffU + 1U);
static int *chosen = (1 ? &data[1] : &other[2]) + 1;
static int *selected[] = {
    0 ? &other[2] : data, 1 ? (0 ? other : &data[1]) : other,
    0 ? 0 : &data[2],     1 ? 0 : &other[1],
    1 ? &data[2] - 1 : 0, 0 ? &missing : &data[2],
};
static struct {
    int key;
    int value;
} object = {3, 42};
static const int *field = 1 ? &object.value : &object.key;
static int answer(void) {
    return 42;
}
static int wrong(void) {
    return -1;
}
static int (*callback)(void) = 0 ? wrong : answer;
static const char *text = (1 ? "abc" : "xyz") + 1;
int main(void) {
    if (from_byte || from_short || from_double || from_extended || from_uint || from_sum)
        return 1;
    if (chosen != &data[2] || *chosen != 42 || selected[0] != data || selected[1] != data + 1 ||
        selected[2] != data + 2 || selected[3] || selected[4] != &data[1] ||
        selected[5] != &data[2])
        return 2;
    if (*field != 42 || callback() != 42 || text[0] != 'b')
        return 3;
    static int *local = 0 ? other : &data[2];
    return *local != 42;
}
