#include <cuno/test.h>

#include <stdint.h>
#include <string.h>

#include <allocator/align.h>
#include <allocator/arena.h>

static bool inside(const Arena *arena, const void *p, size_t size) {
    uintptr_t begin = (uintptr_t)arena->buf;
    uintptr_t end = begin + arena->cap;
    uintptr_t q = (uintptr_t)p;
    return q >= begin && q + size <= end;
}

cuno_test("init starts empty") {
    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    cuno_check_eq(arena.buf, buf);
    cuno_check_eq(arena.cap, 64);
    cuno_check_eq(arena.offset, 0);
}

cuno_test("alloc returns memory inside buffer") {
    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);

    void *p = arena_alloc(&arena, 16, 1);
    cuno_require_ne(p, nullptr);
    cuno_check(inside(&arena, p, 16));
    memset(p, 0xAB, 16);
}

cuno_test("allocations do not overlap") {
    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);

    unsigned char *a = arena_alloc(&arena, 10, 1);
    unsigned char *b = arena_alloc(&arena, 10, 1);
    cuno_require_ne(a, nullptr);
    cuno_require_ne(b, nullptr);
    cuno_check_ge(b, a + 10);
}

cuno_test("alloc respects alignment") {
    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);

    cuno_require_ne(arena_alloc(&arena, 1, 1), nullptr);
    void *p = arena_alloc(&arena, 8, 8);
    cuno_require_ne(p, nullptr);
    cuno_check(align_is_aligned((uintptr_t)p, 8));
    cuno_check_eq(arena.offset, 16);
}

cuno_test("alignment is relative to address not offset") {
    alignas(16) unsigned char raw[65];
    Arena arena;
    arena_init(&arena, raw + 1, 64);

    void *p = arena_alloc(&arena, 4, 8);
    cuno_require_ne(p, nullptr);
    cuno_check(align_is_aligned((uintptr_t)p, 8));
    cuno_check_eq(arena.offset, 7 + 4);
}

cuno_test("exact fit succeeds") {
    alignas(16) unsigned char buf[16];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    cuno_check_ne(arena_alloc(&arena, 16, 1), nullptr);
    cuno_check_eq(arena.offset, 16);
}

cuno_test("alloc fails when full and keeps state") {
    alignas(16) unsigned char buf[16];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    cuno_require_ne(arena_alloc(&arena, 10, 1), nullptr);

    cuno_check_eq(arena_alloc(&arena, 7, 1), nullptr);
    cuno_check_eq(arena.offset, 10);
    cuno_check_ne(arena_alloc(&arena, 6, 1), nullptr);
}

cuno_test("padding counts toward capacity") {
    alignas(16) unsigned char buf[16];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    cuno_require_ne(arena_alloc(&arena, 1, 1), nullptr);

    cuno_check_eq(arena_alloc(&arena, 8, 16), nullptr);
    cuno_check_eq(arena.offset, 1);
}

cuno_test("zero size returns null") {
    alignas(16) unsigned char buf[16];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    cuno_check_eq(arena_alloc(&arena, 0, 1), nullptr);
    cuno_check_eq(arena.offset, 0);
}

cuno_test("huge size does not overflow") {
    alignas(16) unsigned char buf[16];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    cuno_require_ne(arena_alloc(&arena, 1, 1), nullptr);
    cuno_check_eq(arena_alloc(&arena, SIZE_MAX, 1), nullptr);
    cuno_check_eq(arena.offset, 1);
}

cuno_test("empty arena cannot allocate") {
    Arena arena;
    arena_init(&arena, nullptr, 0);
    cuno_check_eq(arena_alloc(&arena, 1, 1), nullptr);
}

cuno_test("reset reuses memory") {
    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);

    void *first = arena_alloc(&arena, 32, 8);
    cuno_require_ne(arena_alloc(&arena, 16, 8), nullptr);
    arena_reset(&arena);
    cuno_check_eq(arena.offset, 0);
    cuno_check_eq(arena_alloc(&arena, 32, 8), first);
}

cuno_test("rewind releases only after mark") {
    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);

    void *kept = arena_alloc(&arena, 8, 8);
    cuno_require_ne(kept, nullptr);

    ArenaMark mark = arena_mark(&arena);
    void *scratch = arena_alloc(&arena, 32, 8);
    cuno_require_ne(scratch, nullptr);

    arena_rewind(&arena, mark);
    cuno_check_eq(arena.offset, 8);
    cuno_check_eq(arena_alloc(&arena, 32, 8), scratch);
}

cuno_test("marks can be nested") {
    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);

    ArenaMark outer = arena_mark(&arena);
    cuno_require_ne(arena_alloc(&arena, 8, 1), nullptr);
    ArenaMark inner = arena_mark(&arena);
    cuno_require_ne(arena_alloc(&arena, 8, 1), nullptr);

    arena_rewind(&arena, inner);
    cuno_check_eq(arena.offset, 8);
    arena_rewind(&arena, outer);
    cuno_check_eq(arena.offset, 0);
}

cuno_test("new allocates typed object") {
    typedef struct Vec3 {
        float x, y, z;
    } Vec3;

    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    cuno_require_ne(arena_alloc(&arena, 1, 1), nullptr);

    Vec3 *v = ARENA_NEW(&arena, Vec3);
    cuno_require_ne(v, nullptr);
    cuno_check(align_is_aligned((uintptr_t)v, alignof(Vec3)));
    *v = (Vec3){1.0f, 2.0f, 3.0f};
    cuno_check_approx(v->z, 3.0f, 0.0f);
}

cuno_test("new array allocates count elements") {
    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);

    int *xs = ARENA_NEW_ARRAY(&arena, int, 10);
    cuno_require_ne(xs, nullptr);
    for (int i = 0; i < 10; i++) {
        xs[i] = i;
    }
    cuno_check_eq(xs[9], 9);
    cuno_check_eq(arena.offset, 10 * sizeof(int));
}

cuno_test("new array detects count overflow") {
    alignas(16) unsigned char buf[64];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    cuno_check_eq(ARENA_NEW_ARRAY(&arena, int, SIZE_MAX / 2), nullptr);
    cuno_check_eq(arena.offset, 0);
}
