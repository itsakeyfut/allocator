#include <cuno/test.h>

#include <stdint.h>
#include <string.h>

#include <allocator/align.h>
#include <allocator/allocator.h>
#include <allocator/arena.h>
#include <allocator/free_list.h>
#include <allocator/pool.h>
#include <allocator/stack.h>

static void fill(unsigned char *p, size_t size, unsigned char tag) { memset(p, tag, size); }

static bool all_equal(const unsigned char *p, size_t size, unsigned char tag) {
    for (size_t i = 0; i < size; i++) {
        if (p[i] != tag) {
            return false;
        }
    }
    return true;
}

static void exercise(Allocator a) {
    unsigned char *p = allocator_alloc(a, 16, 8);
    unsigned char *q = allocator_alloc(a, 32, 16);
    cuno_require_ne(p, nullptr);
    cuno_require_ne(q, nullptr);
    cuno_check(align_is_aligned((uintptr_t)p, 8));
    cuno_check(align_is_aligned((uintptr_t)q, 16));
    fill(p, 16, 0x11);
    fill(q, 32, 0x22);

    q = allocator_realloc(a, q, 32, 64, 16);
    cuno_require_ne(q, nullptr);
    cuno_check(align_is_aligned((uintptr_t)q, 16));
    cuno_check(all_equal(q, 32, 0x22));
    cuno_check(all_equal(p, 16, 0x11));
    fill(q, 64, 0x33);

    allocator_free(a, q, 64, 16);
    allocator_free(a, p, 16, 8);
}

cuno_test("heap passes the common scenario") { exercise(heap_allocator()); }

cuno_test("heap honors large alignments") {
    Allocator heap = heap_allocator();
    size_t aligns[] = {1, 16, 64, 4096};
    for (size_t i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
        unsigned char *p = allocator_alloc(heap, 100, aligns[i]);
        cuno_require_ne(p, nullptr);
        cuno_check(align_is_aligned((uintptr_t)p, aligns[i]));
        fill(p, 100, 0x5A);
        allocator_free(heap, p, 100, aligns[i]);
    }
}

cuno_test("zero size alloc returns null") {
    cuno_check_eq(allocator_alloc(heap_allocator(), 0, 8), nullptr);
}

cuno_test("free null does nothing") { allocator_free(heap_allocator(), nullptr, 16, 8); }

cuno_test("realloc of null allocates") {
    Allocator heap = heap_allocator();
    unsigned char *p = allocator_realloc(heap, nullptr, 0, 24, 8);
    cuno_require_ne(p, nullptr);
    fill(p, 24, 0x7E);
    allocator_free(heap, p, 24, 8);
}

cuno_test("realloc shrink keeps the block and its prefix") {
    Allocator heap = heap_allocator();
    unsigned char *p = allocator_alloc(heap, 64, 8);
    cuno_require_ne(p, nullptr);
    fill(p, 64, 0x42);

    unsigned char *q = allocator_realloc(heap, p, 64, 16, 8);
    cuno_check_eq(q, p);
    cuno_check(all_equal(q, 16, 0x42));
    allocator_free(heap, q, 16, 8);
}

cuno_test("typed new and delete") {
    typedef struct Point {
        double x, y;
    } Point;

    Allocator heap = heap_allocator();
    Point *p = ALLOCATOR_NEW(heap, Point);
    cuno_require_ne(p, nullptr);
    *p = (Point){1.5, 2.5};
    cuno_check_approx(p->y, 2.5, 0.0);
    ALLOCATOR_DELETE(heap, p);
}

cuno_test("arena passes the common scenario") {
    alignas(16) static unsigned char buf[512];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    exercise(arena_interface(&arena));
}

cuno_test("stack passes the common scenario") {
    alignas(16) static unsigned char buf[512];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);
    exercise(stack_allocator_interface(&stack));
    cuno_check_eq(stack.offset, 0);
}

cuno_test("pool passes the common scenario") {
    alignas(16) static unsigned char buf[512];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, 64, 16);
    exercise(pool_allocator_interface(&pool));
    cuno_check_eq(pool.free_count, pool.block_count);
}

cuno_test("free list passes the common scenario") {
    alignas(16) static unsigned char buf[512];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);
    exercise(free_list_allocator_interface(&list));
    cuno_check_eq(list.used, 0);
}

cuno_test("arena grows the last block in place") {
    alignas(16) unsigned char buf[128];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    Allocator a = arena_interface(&arena);

    unsigned char *p = allocator_alloc(a, 16, 8);
    cuno_require_ne(p, nullptr);
    cuno_check(allocator_resize(a, p, 16, 48, 8));
    cuno_check_eq(arena.offset, (size_t)(p - buf) + 48);
}

cuno_test("arena moves a block that is not the last") {
    alignas(16) unsigned char buf[128];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    Allocator a = arena_interface(&arena);

    unsigned char *p = allocator_alloc(a, 16, 8);
    cuno_require_ne(allocator_alloc(a, 8, 8), nullptr);
    cuno_require_ne(p, nullptr);
    fill(p, 16, 0x44);

    cuno_check(!allocator_resize(a, p, 16, 32, 8));
    unsigned char *q = allocator_realloc(a, p, 16, 32, 8);
    cuno_require_ne(q, nullptr);
    cuno_check_ne(q, p);
    cuno_check(all_equal(q, 16, 0x44));
}

cuno_test("stack grows the last block in place") {
    alignas(16) unsigned char buf[256];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);
    Allocator a = stack_allocator_interface(&stack);

    unsigned char *p = allocator_alloc(a, 16, 8);
    cuno_require_ne(p, nullptr);
    cuno_check_eq(allocator_realloc(a, p, 16, 100, 8), p);
    allocator_free(a, p, 100, 8);
    cuno_check_eq(stack.offset, 0);
}

cuno_test("pool rejects requests larger than a block") {
    alignas(16) unsigned char buf[256];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, 32, 16);
    Allocator a = pool_allocator_interface(&pool);

    cuno_check_eq(allocator_alloc(a, 33, 8), nullptr);
    cuno_check_eq(pool.free_count, pool.block_count);

    unsigned char *p = allocator_alloc(a, 32, 16);
    cuno_require_ne(p, nullptr);
    cuno_check(allocator_resize(a, p, 32, 8, 16));
    cuno_check(!allocator_resize(a, p, 8, 64, 16));
}

cuno_test("realloc failure keeps the old block") {
    alignas(16) unsigned char buf[64];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);
    Allocator a = free_list_allocator_interface(&list);

    unsigned char *p = allocator_alloc(a, 16, 8);
    cuno_require_ne(p, nullptr);
    fill(p, 16, 0x66);

    cuno_check_eq(allocator_realloc(a, p, 16, 1000, 8), nullptr);
    cuno_check(all_equal(p, 16, 0x66));
    allocator_free(a, p, 16, 8);
    cuno_check_eq(list.used, 0);
}
