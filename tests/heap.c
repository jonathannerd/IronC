#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
int main(void) {
    unsigned char *data = calloc(257, 5);
    if (!data || ((uintptr_t)data & 15))
        return 1;
    for (int i = 0; i < 1285; i++) {
        if (data[i])
            return 2;
        data[i] = (unsigned char)i;
    }
    data = realloc(data, 131072);
    if (!data || ((uintptr_t)data & 15))
        return 3;
    for (int i = 0; i < 1285; i++)
        if (data[i] != (unsigned char)i)
            return 4;
    memset(data + 1285, 3, 131072 - 1285);
    if (realloc(data, SIZE_MAX) || data[131071] != 3 || calloc(SIZE_MAX, 2))
        return 5;
    data = realloc(data, 128);
    if (!data || data[127] != 127)
        return 6;
    free(data);
    free(NULL);
    data = realloc(NULL, 256);
    if (!data)
        return 7;
    free(data);
    puts("heap ok");
    return 0;
}
