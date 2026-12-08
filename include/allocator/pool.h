#ifndef ALLOCATOR_POOL_H
#define ALLOCATOR_POOL_H

#include <allocator/allocator.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PoolAllocator {
    unsigned char *blocks;
    size_t stride;
    size_t block_count;
    size_t free_count;
    void *free_list;
} PoolAllocator;

ALLOCATOR_API void pool_allocator_init(PoolAllocator *pool, void *buf, size_t cap,
                                       size_t block_size, size_t block_align);
[[nodiscard]] ALLOCATOR_API void *pool_allocator_alloc(PoolAllocator *pool);
ALLOCATOR_API void pool_allocator_free(PoolAllocator *pool, void *ptr);
ALLOCATOR_API void pool_allocator_reset(PoolAllocator *pool);
[[nodiscard]] ALLOCATOR_API Allocator pool_allocator_interface(PoolAllocator *pool);

#ifdef __cplusplus
}
#endif

#endif
