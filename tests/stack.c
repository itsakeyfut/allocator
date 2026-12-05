#include <cuno/test.h>

#include <stdint.h>
#include <string.h>

#include <allocator/align.h>
#include <allocator/stack.h>

cuno_test(init_starts_empty) {
    alignas(16) unsigned char buf[64];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);
    cuno_check_eq(stack.offset, 0);
    cuno_check_eq(stack.last, 0);
}

cuno_test(alloc_returns_aligned_memory) {
    alignas(64) unsigned char buf[256];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    size_t aligns[] = { 1, 2, 8, 16, 64 };
    for (size_t i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
        void *p = stack_allocator_alloc(&stack, 3, aligns[i]);
        cuno_require_ne(p, nullptr);
        cuno_check(align_is_aligned((uintptr_t)p, aligns[i]));
    }
}

cuno_test(misaligned_backing_buffer_still_aligns) {
    alignas(16) unsigned char raw[129];
    StackAllocator stack;
    stack_allocator_init(&stack, raw + 1, 128);

    void *p = stack_allocator_alloc(&stack, 8, 16);
    cuno_require_ne(p, nullptr);
    cuno_check(align_is_aligned((uintptr_t)p, 16));
}

cuno_test(header_space_counts_toward_capacity) {
    alignas(16) unsigned char buf[32];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    size_t room = sizeof buf - 2 * sizeof(size_t);
    cuno_check_eq(stack_allocator_alloc(&stack, room + 1, 1), nullptr);
    cuno_check_ne(stack_allocator_alloc(&stack, room, 1), nullptr);
    cuno_check_eq(stack.offset, sizeof buf);
}

cuno_test(alloc_failure_keeps_state) {
    alignas(16) unsigned char buf[64];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);
    cuno_require_ne(stack_allocator_alloc(&stack, 8, 1), nullptr);
    size_t offset = stack.offset;
    size_t last = stack.last;

    cuno_check_eq(stack_allocator_alloc(&stack, 1000, 1), nullptr);
    cuno_check_eq(stack_allocator_alloc(&stack, SIZE_MAX, 1), nullptr);
    cuno_check_eq(stack_allocator_alloc(&stack, 0, 1), nullptr);
    cuno_check_eq(stack.offset, offset);
    cuno_check_eq(stack.last, last);
}

cuno_test(empty_stack_cannot_allocate) {
    StackAllocator stack;
    stack_allocator_init(&stack, nullptr, 0);
    cuno_check_eq(stack_allocator_alloc(&stack, 1, 1), nullptr);
}

cuno_test(reset_discards_everything) {
    alignas(16) unsigned char buf[128];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    void *first = stack_allocator_alloc(&stack, 8, 8);
    cuno_require_ne(stack_allocator_alloc(&stack, 8, 8), nullptr);
    stack_allocator_reset(&stack);
    cuno_check_eq(stack.offset, 0);
    cuno_check_eq(stack.last, 0);
    cuno_check_eq(stack_allocator_alloc(&stack, 8, 8), first);
}
