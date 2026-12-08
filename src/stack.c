#include <allocator/stack.h>

#include <allocator/align.h>

#include <assert.h>
#include <stdckdint.h>
#include <stdint.h>
#include <string.h>

typedef struct StackHeader {
    size_t prev_offset;
    size_t prev_last;
} StackHeader;

void stack_allocator_init(StackAllocator *stack, void *buf, size_t cap) {
    assert(stack != nullptr);
    assert(buf != nullptr || cap == 0);
    *stack = (StackAllocator){.buf = buf, .cap = cap};
}

void *stack_allocator_alloc(StackAllocator *stack, size_t size, size_t align) {
    assert(stack != nullptr);
    assert(align_is_power_of_two(align));
    if (size == 0) {
        return nullptr;
    }

    size_t effective_align = align > alignof(StackHeader) ? align : alignof(StackHeader);
    uintptr_t after_header = (uintptr_t)stack->buf + stack->offset + sizeof(StackHeader);
    size_t padding = align_padding(after_header, effective_align);

    size_t start;
    size_t end;
    if (ckd_add(&start, stack->offset, padding) || ckd_add(&start, start, sizeof(StackHeader)) ||
        ckd_add(&end, start, size) || end > stack->cap) {
        return nullptr;
    }

    StackHeader header = {.prev_offset = stack->offset, .prev_last = stack->last};
    memcpy(stack->buf + start - sizeof(StackHeader), &header, sizeof header);

    stack->offset = end;
    stack->last = start;
    return stack->buf + start;
}

void stack_allocator_free(StackAllocator *stack, void *ptr) {
    assert(stack != nullptr);
    if (ptr == nullptr) {
        return;
    }

    unsigned char *p = ptr;
    assert(p >= stack->buf && p < stack->buf + stack->cap);
    assert((size_t)(p - stack->buf) == stack->last);

    StackHeader header;
    memcpy(&header, p - sizeof(StackHeader), sizeof header);
    stack->offset = header.prev_offset;
    stack->last = header.prev_last;
}

void stack_allocator_reset(StackAllocator *stack) {
    assert(stack != nullptr);
    stack->offset = 0;
    stack->last = 0;
}

static void *stack_vtable_alloc(void *ctx, size_t size, size_t align) {
    return stack_allocator_alloc(ctx, size, align);
}

static bool stack_vtable_resize(void *ctx, void *ptr, size_t old_size, size_t new_size,
                                size_t align) {
    (void)align;
    StackAllocator *stack = ctx;
    size_t start = (size_t)((unsigned char *)ptr - stack->buf);
    if (start != stack->last) {
        return new_size <= old_size;
    }
    if (new_size > stack->cap - start) {
        return false;
    }
    stack->offset = start + new_size;
    return true;
}

static void stack_vtable_free(void *ctx, void *ptr, size_t size, size_t align) {
    (void)size;
    (void)align;
    stack_allocator_free(ctx, ptr);
}

static const AllocatorVTable STACK_VTABLE = {
    .alloc = stack_vtable_alloc,
    .resize = stack_vtable_resize,
    .free = stack_vtable_free,
};

Allocator stack_allocator_interface(StackAllocator *stack) {
    assert(stack != nullptr);
    return (Allocator){.ctx = stack, .vtable = &STACK_VTABLE};
}

#ifdef CUNO_TEST
#include <cuno/test.h>

cuno_test("header is aligned for its members") {
    cuno_check_eq(sizeof(StackHeader) % alignof(StackHeader), 0);
}

cuno_test("alloc writes header just before the block") {
    alignas(16) unsigned char buf[64];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    unsigned char *a = stack_allocator_alloc(&stack, 4, 1);
    unsigned char *b = stack_allocator_alloc(&stack, 4, 1);
    cuno_require_ne(a, nullptr);
    cuno_require_ne(b, nullptr);

    StackHeader header;
    memcpy(&header, b - sizeof(StackHeader), sizeof header);
    cuno_check_eq(header.prev_offset, (size_t)(a + 4 - buf));
    cuno_check_eq(header.prev_last, (size_t)(a - buf));
}
#endif
