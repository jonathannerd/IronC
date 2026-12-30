#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(_Alignof(max_align_t) == 16, "x86-64 alignment");
_Static_assert(sizeof(max_align_t) == 32, "Linux max_align_t layout");
static _Alignas(max_align_t) char global;
int main(void) {
    _Alignas(max_align_t) char local;
    if (((uintptr_t)&local | (uintptr_t)&global) & 15)
        return 1;
    unsigned char pattern[256];
    for (size_t a = 1; a <= 65536; a *= 2) {
        for (int j = 1; j <= 3; j++) {
            size_t n = a * j;
            unsigned char *p = aligned_alloc(a, n);
            if (!p || ((uintptr_t)p & (a - 1)))
                return 2;
            for (size_t i = 0; i < sizeof pattern; i++)
                pattern[i] = (unsigned char)(i * 31 + j);
            for (size_t i = 0; i < n; i += sizeof pattern)
                memcpy(p + i, pattern, n - i < sizeof pattern ? n - i : sizeof pattern);
            if (realloc(p, SIZE_MAX) || errno != ENOMEM || *p != j)
                return 3;
            unsigned char *q = realloc(p, n + 8192);
            if (!q || ((uintptr_t)q & 15))
                return 4;
            for (size_t i = 0; i < n; i += sizeof pattern)
                if (memcmp(q + i, pattern, n - i < sizeof pattern ? n - i : sizeof pattern))
                    return 5;
            free(q);
        }
    }
    if (aligned_alloc(3, 12) || errno != EINVAL || aligned_alloc(16, 7) || errno != EINVAL ||
        aligned_alloc(0, 1) || errno != EINVAL || aligned_alloc(16, SIZE_MAX - 15) ||
        errno != ENOMEM)
        return 6;
    free(aligned_alloc(32, 0));
    return 0;
}
