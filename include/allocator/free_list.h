#ifndef ALLOCATOR_FREE_LIST_H
#define ALLOCATOR_FREE_LIST_H

#include <allocator/allocator.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FreeListAllocator {
    unsigned char *base;
    size_t cap;
    size_t used;
    unsigned char *head;
} FreeListAllocator;

typedef struct FreeListStats {
    size_t free_bytes;
    size_t largest_free;
    size_t free_regions;
} FreeListStats;

ALLOCATOR_API void free_list_allocator_init(FreeListAllocator *list, void *buf, size_t cpa);
[[nodiscard]] ALLOCATOR_API void *free_list_allocator_alloc(FreeListAllocator *list, size_t size,
                                                            size_t align);
ALLOCATOR_API void free_list_allocator_free(FreeListAllocator *list, void *ptr);
ALLOCATOR_API void free_list_allocator_reset(FreeListAllocator *list);
[[nodiscard]] ALLOCATOR_API FreeListStats free_list_allocator_stats(const FreeListAllocator *list);
[[nodiscard]] ALLOCATOR_API Allocator free_list_allocator_interface(FreeListAllocator *list);

#ifdef __cplusplus
}
#endif

#endif
