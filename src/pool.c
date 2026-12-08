#include <allocator/pool.h>

#include <allocator/align.h>

#include <assert.h>
#include <stdckdint.h>
#include <stdint.h>
#include <string.h>

static bool compute_stride(size_t block_size, size_t block_align, size_t *out) {
    size_t size = block_size > sizeof(void *) ? block_size : sizeof(void *);
    size_t align = block_align > alignof(void *) ? block_align : alignof(void *);
    return !ckd_add(out, size, align_padding(size, align));
}

typedef struct FreeNode {
    void *next;
} FreeNode;

static void *next_of(const void *block) {
    FreeNode node;
    memcpy(&node, block, sizeof node);
    return node.next;
}

static void set_next(void *block, void *next) {
    FreeNode node = {.next = next};
    memcpy(block, &node, sizeof node);
}

void pool_allocator_init(PoolAllocator *pool, void *buf, size_t cap, size_t block_size,
                         size_t block_align) {
    assert(pool != nullptr);
    assert(buf != nullptr || cap == 0);
    assert(block_size > 0);
    assert(align_is_power_of_two(block_align));

    *pool = (PoolAllocator){};

    size_t stride;
    if (!compute_stride(block_size, block_align, &stride)) {
        return;
    }
    size_t align = block_align > alignof(void *) ? block_align : alignof(void *);
    size_t lead = align_padding((uintptr_t)buf, align);
    if (cap < lead || (cap - lead) / stride == 0) {
        return;
    }

    pool->blocks = (unsigned char *)buf + lead;
    pool->stride = stride;
    pool->block_count = (cap - lead) / stride;
    pool_allocator_reset(pool);
}

void *pool_allocator_alloc(PoolAllocator *pool) {
    assert(pool != nullptr);
    void *block = pool->free_list;
    if (block == nullptr) {
        return nullptr;
    }
    pool->free_list = next_of(block);
    pool->free_count--;
    return block;
}

#ifndef NDEBUG
static bool owns_block(const PoolAllocator *pool, const unsigned char *p) {
    if (pool->block_count == 0 || p < pool->blocks) {
        return false;
    }
    size_t distance = (size_t)(p - pool->blocks);
    return distance / pool->stride < pool->block_count && distance % pool->stride == 0;
}

static bool is_free(const PoolAllocator *pool, const void *p) {
    for (const void *block = pool->free_list; block != nullptr; block = next_of(block)) {
        if (block == p) {
            return true;
        }
    }
    return false;
}
#endif

void pool_allocator_free(PoolAllocator *pool, void *ptr) {
    assert(pool != nullptr);
    if (ptr == nullptr) {
        return;
    }
    assert(owns_block(pool, ptr));
    assert(!is_free(pool, ptr));

    set_next(ptr, pool->free_list);
    pool->free_list = ptr;
    pool->free_count++;
}

void pool_allocator_reset(PoolAllocator *pool) {
    assert(pool != nullptr);
    pool->free_list = nullptr;
    for (size_t i = pool->block_count; i > 0; i--) {
        void *block = pool->blocks + (i - 1) * pool->stride;
        set_next(block, pool->free_list);
        pool->free_list = block;
    }
    pool->free_count = pool->block_count;
}

static void *pool_vtable_alloc(void *ctx, size_t size, size_t align) {
    PoolAllocator *pool = ctx;
    if (size > pool->stride) {
        return nullptr;
    }
    void *block = pool_allocator_alloc(pool);
    if (block != nullptr && !align_is_aligned((uintptr_t)block, align)) {
        pool_allocator_free(pool, block);
        return nullptr;
    }
    return block;
}

static bool pool_vtable_resize(void *ctx, void *ptr, size_t old_size, size_t new_size,
                               size_t align) {
    (void)ptr;
    (void)old_size;
    (void)align;
    const PoolAllocator *pool = ctx;
    return new_size <= pool->stride;
}

static void pool_vtable_free(void *ctx, void *ptr, size_t size, size_t align) {
    (void)size;
    (void)align;
    pool_allocator_free(ctx, ptr);
}

static const AllocatorVTable POOL_VTABLE = {
    .alloc = pool_vtable_alloc,
    .resize = pool_vtable_resize,
    .free = pool_vtable_free,
};

Allocator pool_allocator_interface(PoolAllocator *pool) {
    assert(pool != nullptr);
    return (Allocator){.ctx = pool, .vtable = &POOL_VTABLE};
}

#ifdef CUNO_TEST
#include <cuno/test.h>

cuno_test("stride holds at least a pointer") {
    size_t stride = 0;
    cuno_require(compute_stride(1, 1, &stride));
    cuno_check_eq(stride, sizeof(void *));
}

cuno_test("stride is a multiple of the alignment") {
    size_t stride = 0;
    cuno_require(compute_stride(sizeof(void *) + 4, alignof(void *), &stride));
    cuno_check_eq(stride, 2 * sizeof(void *));
    cuno_require(compute_stride(8, 64, &stride));
    cuno_check_eq(stride, 64);
    cuno_require(compute_stride(24, 8, &stride));
    cuno_check_eq(stride, 24);
}

cuno_test("stride overflow is detected") {
    size_t stride = 0;
    cuno_check(!compute_stride(SIZE_MAX, 16, &stride));
}
#endif
