#ifndef ALLOCATOR_STACK_H
#define ALLOCATOR_STACK_H

#include <allocator/allocator.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct StackAllocator {
    unsigned char *buf;
    size_t cap;
    size_t offset;
    size_t last;
} StackAllocator;

ALLOCATOR_API void stack_allocator_init(StackAllocator *stack, void *buf, size_t cap);
[[nodiscard]] ALLOCATOR_API void *stack_allocator_alloc(StackAllocator *stack, size_t size,
                                                        size_t align);
ALLOCATOR_API void stack_allocator_free(StackAllocator *stack, void *ptr);
ALLOCATOR_API void stack_allocator_reset(StackAllocator *stack);
[[nodiscard]] ALLOCATOR_API Allocator stack_allocator_interface(StackAllocator *stack);

#ifdef __cplusplus
}
#endif

#endif
