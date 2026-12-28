#include "lz4.h"
#include "lz4hc.h"
#include "lz4frame.h"
#include "lz4file.h"
#include "xxhash.h"
#include <stdio.h>
#include <string.h>

enum { N = 131072 };
static char input[N], copy[N], compressed[2 * N];

static int verify(int n, int size) {
    memset(copy, 0, sizeof copy);
    return n > 0 && LZ4_decompress_safe(compressed, copy, n, size) == size &&
           !memcmp(input, copy, size);
}

int main(void) {
    unsigned state = 49;
    for (int i = 0; i < N; i++) {
        state = 1664525U * state + 1013904223U;
        input[i] = i % 1024 < 192 ? (char)(state >> 24) : (char)(i % 17);
    }
    for (int i = 1; i <= N; i *= 2) {
        if (!verify(LZ4_compress_default(input, compressed, i, sizeof compressed), i))
            return 1;
        if (!verify(LZ4_compress_HC(input, compressed, i, sizeof compressed, 9), i))
            return 2;
    }
    FILE *f = tmpfile();
    if (!f)
        return 3;
    LZ4_writeFile_t *w;
    if (LZ4F_isError(LZ4F_writeOpen(&w, f, NULL)) || LZ4F_write(w, input, N) != N ||
        LZ4F_isError(LZ4F_writeClose(w)))
        return 4;
    rewind(f);
    memset(copy, 0, N);
    LZ4_readFile_t *r;
    if (LZ4F_isError(LZ4F_readOpen(&r, f)) || LZ4F_read(r, copy, N) != N ||
        LZ4F_isError(LZ4F_readClose(r)) || memcmp(input, copy, N))
        return 5;
    fclose(f);
    printf("LZ4 %s: 36 blocks + frame, %d bytes, XXH32=%08x\n", LZ4_versionString(), N,
           XXH32(copy, N, 0));
    return 0;
}
