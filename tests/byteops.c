#include <string.h>

// Exercise aligned and misaligned addresses, zero lengths and high bytes.
// Check actual bytes independently of the other library functions.
int main(void) {
    unsigned char src[96], dst[96];
    for (unsigned shift = 0; shift < 8; shift++) {
        unsigned char *a = src + shift;
        unsigned char *b = dst + 15 - shift;
        for (unsigned n = 0; n <= 64; n++) {
            for (unsigned j = 0; j < 96; j++)
                dst[j] = 7;
            for (unsigned j = 0; j < n; j++)
                a[j] = 128 + j;
            a[n] = 0;
            if (memset(b, 0x1fe, n) != b)
                return 1;
            for (unsigned j = 0; j < 96; j++) {
                int changed = j >= 15 - shift && j < 15 - shift + n;
                if (dst[j] != (changed ? 0xfe : 7))
                    return 2;
            }
            if (memcpy(b, a, n) != b || b[-1] != 7 || b[n] != 7)
                return 3;
            for (unsigned j = 0; j < n; j++)
                if (b[j] != 128 + j)
                    return 4;
            if (memcmp(a, b, n) || memcmp(a, b, n + 1) >= 0)
                return 5;
            const char *s = (char *)a, *t = (char *)b;
            b[n + 1] = 0;
            if (strlen(s) != n || strlen(t) != n + 1 || strncmp(s, t, n) || strcmp(s, t) >= 0)
                return 6;
            b[n] = 0;
            a[n + 1] = 254;
            if (strcmp(s, t) || strncmp(s, t, n + 2) || memcmp(a, b, n + 2) <= 0)
                return 7;
            if (n) {
                b[n - 1] = 126;
                if (strcmp(s, t) <= 0 || strncmp(s, t, n) <= 0 || memcmp(a, b, n) <= 0)
                    return 8;
            }
        }
    }
    for (unsigned gap = 0; gap <= 8; gap++) {
        for (unsigned i = 0; i < 96; i++)
            dst[i] = i;
        if (memmove(dst, dst + gap, 80) != dst)
            return 9;
        for (unsigned i = 0; i < 80; i++)
            if (dst[i] != i + gap)
                return 10;
        if (memmove(dst + gap, dst, 80) != dst + gap)
            return 11;
        for (unsigned i = 0; i < 80; i++)
            if (dst[i + gap] != i + gap)
                return 12;
    }
    return 0;
}
