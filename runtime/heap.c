#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// One zero-filled anonymous Linux mapping per allocation. Retain the
// original base since an over-aligned payload can skip several pages.
typedef struct {
    void *base;
    size_t length, capacity, requested;
} Header;

long __iron_map(size_t n);
long __iron_unmap(void *p, size_t n);

static void *allocate(size_t n, size_t alignment) {
    // mmap supplies page alignment and the header preserves 16-byte
    // alignment. Budget only the additional padding a larger power needs.
    size_t slack = alignment > 16 ? alignment - 16 : 0;
    size_t limit = SIZE_MAX / 2 - sizeof(Header) - 4095;
    if (slack > limit || n > limit - slack) {
        errno = ENOMEM;
        return NULL;
    }
    size_t length = (n + sizeof(Header) + slack + 4095) & ~4095UL;
    long result = __iron_map(length);
    if (result < 0) {
        errno = -result;
        return NULL;
    }
    uintptr_t start = (uintptr_t)result + sizeof(Header);
    uintptr_t payload = (start + alignment - 1) & ~(alignment - 1);
    Header *h = (Header *)(payload - sizeof(Header));
    h->base = (void *)result;
    h->length = length;
    h->capacity = length - (payload - (uintptr_t)result);
    h->requested = n;
    return (void *)payload;
}
void *malloc(size_t n) {
    return allocate(n, 16);
}
void *aligned_alloc(size_t alignment, size_t size) {
    if (!alignment || (alignment & (alignment - 1)) || size % alignment) {
        errno = EINVAL;
        return NULL;
    }
    return allocate(size, alignment);
}
void *calloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) {
        errno = ENOMEM;
        return NULL;
    }
    return malloc(count * size);
}
void free(void *ptr) {
    if (ptr) {
        Header *h = (Header *)ptr - 1;
        __iron_unmap(h->base, h->length);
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
