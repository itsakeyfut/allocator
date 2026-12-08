#include <allocator/allocator.h>

#include <allocator/align.h>

#include <stdckdint.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct HeapPrefix {
    void *raw;
} HeapPrefix;

static bool needs_manual_alignment(size_t align) { return align > alignof(max_align_t); }

static void *heap_alloc(void *ctx, size_t size, size_t align) {
    (void)ctx;
    if (!needs_manual_alignment(align)) {
        return malloc(size);
    }

    size_t total;
    if (ckd_add(&total, size, sizeof(HeapPrefix)) || ckd_add(&total, total, align - 1)) {
        return nullptr;
    }
    unsigned char *raw = malloc(total);
    if (raw == nullptr) {
        return nullptr;
    }

    unsigned char *aligned = raw + sizeof(HeapPrefix);
    aligned += align_padding((uintptr_t)aligned, align);
    HeapPrefix prefix = {.raw = raw};
    memcpy(aligned - sizeof(HeapPrefix), &prefix, sizeof prefix);
    return aligned;
}

static bool heap_resize(void *ctx, void *ptr, size_t old_size, size_t new_size, size_t align) {
    (void)ctx;
    (void)ptr;
    (void)align;
    return new_size <= old_size;
}

static void heap_free(void *ctx, void *ptr, size_t size, size_t align) {
    (void)ctx;
    (void)size;
    if (!needs_manual_alignment(align)) {
        free(ptr);
        return;
    }
    HeapPrefix prefix;
    memcpy(&prefix, (unsigned char *)ptr - sizeof(HeapPrefix), sizeof prefix);
    free(prefix.raw);
}

static const AllocatorVTable HEAP_VTABLE = {
    .alloc = heap_alloc,
    .resize = heap_resize,
    .free = heap_free,
};

Allocator heap_allocator(void) { return (Allocator){.ctx = nullptr, .vtable = &HEAP_VTABLE}; }