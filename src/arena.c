#include <allocator/arena.h>

#include <allocator/align.h>

#include <assert.h>
#include <stdckdint.h>
#include <stdint.h>

void arena_init(Arena *arena, void *buf, size_t cap) {
    assert(arena != nullptr);
    assert(buf != nullptr || cap == 0);
    *arena = (Arena){.buf = buf, .cap = cap};
}

void *arena_alloc(Arena *arena, size_t size, size_t align) {
    assert(arena != nullptr);
    assert(align_is_power_of_two(align));
    if (size == 0) {
        return nullptr;
    }

    uintptr_t current = (uintptr_t)arena->buf + arena->offset;
    size_t padding = align_padding(current, align);

    size_t start;
    size_t end;
    if (ckd_add(&start, arena->offset, padding) || ckd_add(&end, start, size) || end > arena->cap) {
        return nullptr;
    }

    arena->offset = end;
    return arena->buf + start;
}

void *arena_alloc_array(Arena *arena, size_t count, size_t size, size_t align) {
    size_t total;
    if (ckd_mul(&total, count, size)) {
        return nullptr;
    }
    return arena_alloc(arena, total, align);
}

void arena_reset(Arena *arena) {
    assert(arena != nullptr);
    arena->offset = 0;
}

ArenaMark arena_mark(const Arena *arena) {
    assert((arena != nullptr));
    return (ArenaMark){.offset = arena->offset};
}

void arena_rewind(Arena *arena, ArenaMark mark) {
    assert(arena != nullptr);
    assert(mark.offset <= arena->offset);
    arena->offset = mark.offset;
}

static void *arena_vtable_alloc(void *ctx, size_t size, size_t align) {
    return arena_alloc(ctx, size, align);
}

static bool arena_vtable_resize(void *ctx, void *ptr, size_t old_size, size_t new_size,
                                size_t align) {
    (void)align;
    Arena *arena = ctx;
    size_t start = (size_t)((unsigned char *)ptr - arena->buf);
    if (new_size <= old_size) {
        return true;
    }
    if (start + old_size != arena->offset || new_size > arena->cap - start) {
        return false;
    }
    arena->offset = start + new_size;
    return true;
}

static void arena_vtable_free(void *ctx, void *ptr, size_t size, size_t align) {
    (void)ctx;
    (void)ptr;
    (void)size;
    (void)align;
}

static const AllocatorVTable ARENA_VTABLE = {
    .alloc = arena_vtable_alloc,
    .resize = arena_vtable_resize,
    .free = arena_vtable_free,
};

Allocator arena_interface(Arena *arena) {
    assert(arena != nullptr);
    return (Allocator){.ctx = arena, .vtable = &ARENA_VTABLE};
}
