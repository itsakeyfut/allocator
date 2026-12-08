#include <allocator/allocator.h>

#include <allocator/align.h>

#include <assert.h>
#include <string.h>

void *allocator_alloc(Allocator allocator, size_t size, size_t align) {
    assert(allocator.vtable != nullptr);
    assert(align_is_power_of_two(align));
    if (size == 0) {
        return nullptr;
    }
    return allocator.vtable->alloc(allocator.ctx, size, align);
}

bool allocator_resize(Allocator allocator, void *ptr, size_t old_size, size_t new_size,
                      size_t align) {
    assert(allocator.vtable != nullptr);
    assert(ptr != nullptr);
    assert(old_size > 0 && new_size > 0);
    assert(align_is_power_of_two(align));
    if (new_size == old_size) {
        return true;
    }
    return allocator.vtable->resize(allocator.ctx, ptr, old_size, new_size, align);
}

void *allocator_realloc(Allocator allocator, void *ptr, size_t old_size, size_t new_size,
                        size_t align) {
    if (ptr == nullptr) {
        return allocator_alloc(allocator, new_size, align);
    }
    if (allocator_resize(allocator, ptr, old_size, new_size, align)) {
        return ptr;
    }

    void *moved = allocator_alloc(allocator, new_size, align);
    if (moved == nullptr) {
        return nullptr;
    }
    memcpy(moved, ptr, old_size < new_size ? old_size : new_size);
    allocator_free(allocator, ptr, old_size, align);
    return moved;
}

void allocator_free(Allocator allocator, void *ptr, size_t size, size_t align) {
    assert(allocator.vtable != nullptr);
    if (ptr == nullptr) {
        return;
    }
    allocator.vtable->free(allocator.ctx, ptr, size, align);
}
