#include <allocator/failing.h>

#include <assert.h>

static void *failing_alloc(void *ctx, size_t size, size_t align) {
    FailingAllocator *failing = ctx;
    if (failing->alloc_count >= failing->fail_index) {
        return nullptr;
    }
    void *ptr = allocator_alloc(failing->backing, size, align);
    if (ptr != nullptr) {
        failing->alloc_count++;
    }
    return ptr;
}

static bool failing_resize(void *ctx, void *ptr, size_t old_size, size_t new_size, size_t align) {
    FailingAllocator *failing = ctx;
    if (new_size > old_size && failing->alloc_count >= failing->fail_index) {
        return false;
    }
    return allocator_resize(failing->backing, ptr, old_size, new_size, align);
}

static void failing_free(void *ctx, void *ptr, size_t size, size_t align) {
    FailingAllocator *failing = ctx;
    failing->free_count++;
    allocator_free(failing->backing, ptr, size, align);
}

static const AllocatorVTable FAILING_VTABLE = {
    .alloc = failing_alloc,
    .resize = failing_resize,
    .free = failing_free,
};

void failing_allocator_init(FailingAllocator *failing, Allocator backing, size_t fail_index) {
    assert(failing != nullptr);
    assert(backing.vtable != nullptr);
    *failing = (FailingAllocator){.backing = backing, .fail_index = fail_index};
}

Allocator failing_allocator_interface(FailingAllocator *failing) {
    assert(failing != nullptr);
    return (Allocator){.ctx = failing, .vtable = &FAILING_VTABLE};
}
