#include <cuno/test.h>

#include <stdint.h>
#include <string.h>

#include <allocator/align.h>
#include <allocator/stack.h>

cuno_test("init starts empty") {
    alignas(16) unsigned char buf[64];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);
    cuno_check_eq(stack.offset, 0);
    cuno_check_eq(stack.last, 0);
}

cuno_test("alloc returns aligned memory") {
    alignas(64) unsigned char buf[256];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    size_t aligns[] = {1, 2, 8, 16, 64};
    for (size_t i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
        void *p = stack_allocator_alloc(&stack, 3, aligns[i]);
        cuno_require_ne(p, nullptr);
        cuno_check(align_is_aligned((uintptr_t)p, aligns[i]));
    }
}

cuno_test("misaligned backing buffer still aligns") {
    alignas(16) unsigned char raw[129];
    StackAllocator stack;
    stack_allocator_init(&stack, raw + 1, 128);

    void *p = stack_allocator_alloc(&stack, 8, 16);
    cuno_require_ne(p, nullptr);
    cuno_check(align_is_aligned((uintptr_t)p, 16));
}

cuno_test("header space counts toward capacity") {
    alignas(16) unsigned char buf[32];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    size_t room = sizeof buf - 2 * sizeof(size_t);
    cuno_check_eq(stack_allocator_alloc(&stack, room + 1, 1), nullptr);
    cuno_check_ne(stack_allocator_alloc(&stack, room, 1), nullptr);
    cuno_check_eq(stack.offset, sizeof buf);
}

cuno_test("alloc failure keeps state") {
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

cuno_test("empty stack cannot allocate") {
    StackAllocator stack;
    stack_allocator_init(&stack, nullptr, 0);
    cuno_check_eq(stack_allocator_alloc(&stack, 1, 1), nullptr);
}

cuno_test("reset discards everything") {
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

cuno_test("free restores previous state") {
    alignas(16) unsigned char buf[128];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    cuno_require_ne(stack_allocator_alloc(&stack, 5, 1), nullptr);
    size_t offset = stack.offset;
    size_t last = stack.last;

    void *p = stack_allocator_alloc(&stack, 8, 16);
    cuno_require_ne(p, nullptr);
    stack_allocator_free(&stack, p);
    cuno_check_eq(stack.offset, offset);
    cuno_check_eq(stack.last, last);
}

cuno_test("lifo frees empty the stack") {
    alignas(16) unsigned char buf[256];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    void *a = stack_allocator_alloc(&stack, 10, 8);
    void *b = stack_allocator_alloc(&stack, 20, 16);
    void *c = stack_allocator_alloc(&stack, 30, 4);
    cuno_require_ne(a, nullptr);
    cuno_require_ne(b, nullptr);
    cuno_require_ne(c, nullptr);

    stack_allocator_free(&stack, c);
    stack_allocator_free(&stack, b);
    stack_allocator_free(&stack, a);
    cuno_check_eq(stack.offset, 0);
    cuno_check_eq(stack.last, 0);
}

cuno_test("freed space is reused") {
    alignas(16) unsigned char buf[128];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    void *first = stack_allocator_alloc(&stack, 16, 8);
    cuno_require_ne(first, nullptr);
    stack_allocator_free(&stack, first);
    cuno_check_eq(stack_allocator_alloc(&stack, 16, 8), first);
}

cuno_test("free null does nothing") {
    alignas(16) unsigned char buf[64];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);
    cuno_require_ne(stack_allocator_alloc(&stack, 8, 1), nullptr);
    size_t offset = stack.offset;

    stack_allocator_free(&stack, nullptr);
    cuno_check_eq(stack.offset, offset);
}

static uint32_t next_random(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

cuno_test("random lifo operations keep blocks intact") {
    enum { MAX_BLOCKS = 64, STEPS = 3000 };
    alignas(64) static unsigned char buf[8192];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);

    unsigned char *blocks[MAX_BLOCKS];
    size_t sizes[MAX_BLOCKS];
    unsigned char tags[MAX_BLOCKS];
    size_t count = 0;
    uint32_t seed = 2026;

    for (int step = 0; step < STEPS; step++) {
        uint32_t r = next_random(&seed);
        bool push = count == 0 || (count < MAX_BLOCKS && r % 3 != 0);

        if (push) {
            size_t size = 1 + r % 100;
            size_t align = (size_t)1 << (r % 7);
            unsigned char *p = stack_allocator_alloc(&stack, size, align);
            if (p == nullptr) {
                continue;
            }
            cuno_require(align_is_aligned((uintptr_t)p, align));
            unsigned char tag = (unsigned char)(step & 0xFF);
            memset(p, tag, size);
            blocks[count] = p;
            sizes[count] = size;
            tags[count] = tag;
            count++;
        } else {
            count--;
            for (size_t i = 0; i < sizes[count]; i++) {
                cuno_require_eq(blocks[count][i], tags[count]);
            }
            stack_allocator_free(&stack, blocks[count]);
        }
    }

    while (count > 0) {
        count--;
        stack_allocator_free(&stack, blocks[count]);
    }
    cuno_check_eq(stack.offset, 0);
}
