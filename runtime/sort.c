#include <stdlib.h>

// A binary max heap keeps every comparator argument inside the caller's
// array. Swap whole representations, including padding and unaligned bytes.
typedef int (*Compare)(const void *, const void *);
static void swap_bytes(unsigned char *a, unsigned char *b, size_t width) {
    for (size_t i = 0; i < width; ++i) {
        unsigned char byte = a[i];
        a[i] = b[i];
        b[i] = byte;
    }
}
static void sift(unsigned char *base, size_t root, size_t count, size_t width, Compare cmp) {
    // Test for a child before multiplying the index by two.
    while (root < count / 2) {
        size_t child = root * 2 + 1;
        unsigned char *large = base + child * width;
        if (child + 1 < count && cmp(large, large + width) < 0) {
            ++child;
            large += width;
        }
        unsigned char *parent = base + root * width;
        if (cmp(parent, large) >= 0)
            break;
        swap_bytes(parent, large, width);
        root = child;
    }
}
void qsort(void *array, size_t count, size_t width, Compare cmp) {
    unsigned char *base = array;
    for (size_t i = count / 2; i; --i)
        sift(base, i - 1, count, width, cmp);
    while (count > 1) {
        --count;
        swap_bytes(base, base + count * width, width);
        sift(base, 0, count, width, cmp);
    }
}
void *bsearch(const void *key, const void *array, size_t count, size_t width, Compare cmp) {
    const unsigned char *base = array;
    size_t low = 0, high = count;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        const unsigned char *item = base + mid * width;
        int order = cmp(key, item);
        if (!order)
            return (void *)item;
        if (order < 0)
            high = mid;
        else
            low = mid + 1;
    }
    return NULL;
}
