#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Linux-only, one anonymous private mapping per allocation. The kernel
// supplies zeroed pages. Keep payloads 16-byte aligned after the header.
typedef struct {
    size_t capacity, requested;
} Header;

long __iron_map(size_t n);
long __iron_unmap(void *p, size_t n);

void *malloc(size_t n) {
    if (n > SIZE_MAX / 2 - sizeof(Header) - 4095)
        return NULL;
    size_t length = (n + sizeof(Header) + 4095) & ~4095UL;
    long result = __iron_map(length);
    if (result < 0)
        return NULL;
    Header *h = (Header *)result;
    h->capacity = length - sizeof(Header);
    h->requested = n;
    return h + 1;
}
void *calloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size)
        return NULL;
    return malloc(count * size);
}
void free(void *ptr) {
    if (ptr) {
        Header *h = (Header *)ptr - 1;
        __iron_unmap(h, h->capacity + sizeof(Header));
    }
}
void *realloc(void *ptr, size_t size) {
    if (!ptr)
        return malloc(size);
    if (!size) {
        free(ptr);
        return NULL;
    }
    Header *h = (Header *)ptr - 1;
    if (size <= h->capacity) {
        h->requested = size;
        return ptr;
    }
    void *next = malloc(size);
    if (next) {
        memcpy(next, ptr, h->requested);
        free(ptr);
    }
    return next;
}
