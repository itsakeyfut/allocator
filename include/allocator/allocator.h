#ifndef ALLOCATOR_ALLOCATOR_H
#define ALLOCATOR_ALLOCATOR_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AllocatorVTable {
    void *(*alloc)(void *ctx, size_t size, size_t align);
    bool (*resize)(void *ctx, void *ptr, size_t old_size, size_t new_size, size_t align);
    void (*free)(void *ctx, void *ptr, size_t size, size_t align);
} AllocatorVTable;

typedef struct Allocator {
    void *ctx;
    const AllocatorVTable *vtable;
} Allocator;

[[nodiscard]] ALLOCATOR_API void *allocator_alloc(Allocator allocator, size_t size, size_t align);
[[nodiscard]] ALLOCATOR_API bool allocator_resize(Allocator allocator, void *ptr, size_t old_size,
                                                  size_t new_size, size_t align);
[[nodiscard]] ALLOCATOR_API void *allocator_realloc(Allocator allocator, void *ptr, size_t old_size,
                                                    size_t new_size, size_t align);
ALLOCATOR_API void allocator_free(Allocator allocator, void *ptr, size_t size, size_t align);

[[nodiscard]] ALLOCATOR_API Allocator heap_allocator(void);

#define ALLOCATOR_NEW(allocator, T) ((T *)allocator_alloc((allocator), sizeof(T), alignof(T)))
#define ALLOCATOR_DELETE(allocator, ptr)                                                           \
    allocator_free((allocator), (ptr), sizeof *(ptr), alignof(typeof(*(ptr))))

#ifdef __cplusplus
}
#endif

#endif
