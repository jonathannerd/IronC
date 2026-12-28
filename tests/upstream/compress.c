#include "lz4.h"
#include "zlib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { N = 8192 };
static unsigned char input[N], copy[N], compressed[N * 2];

int main(void) {
    unsigned state = 17;
    for (unsigned j = 0; j < N; j++) {
        state = state * 1664525 + 1013904223;
        input[j] = j % 101 < 9 ? (unsigned char)(state >> 24) : (unsigned char)(j % 15);
    }
    int n = LZ4_compress_default((char *)input, (char *)compressed, N, 2 * N);
    if (n <= 0 || n >= N || LZ4_decompress_safe((char *)compressed, (char *)copy, n, N) != N ||
        memcmp(input, copy, N))
        return 1;
    puts("LZ4 8192 bytes ok");
    memset(copy, 0, N);
    uLongf len = 2 * N, out = N;
    if (compress2(compressed, &len, input, N, 6) != Z_OK || len >= N ||
        uncompress(copy, &out, compressed, len) != Z_OK || out != N || memcmp(input, copy, N))
        return 2;
    if (crc32(0, input, N) != crc32(0, copy, N))
        return 3;
    compressed[len - 1] ^= 1;
    if (uncompress(copy, &out, compressed, len) != Z_DATA_ERROR)
        return 4;
    puts("zlib 8192 bytes ok, bad checksum rejected");
    return 0;
}
