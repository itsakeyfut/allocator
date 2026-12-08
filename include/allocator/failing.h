#ifndef ALLOCATOR_FAILING_H
#define ALLOCATOR_FAILING_H

#include <stddef.h>

#include <allocator/allocator.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FailingAllocator {
    Allocator backing;
    size_t fail_index;
    size_t alloc_count;
    size_t free_count;
} FailingAllocator;

ALLOCATOR_API void failing_allocator_init(FailingAllocator *failing, Allocator backing,
                                          size_t fail_index);
[[nodiscard]] ALLOCATOR_API Allocator failing_allocator_interface(FailingAllocator *failing);

#ifdef __cplusplus
}
#endif

#endif
