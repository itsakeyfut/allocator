#include <cuno/test.h>

#include <stdint.h>
#include <string.h>

#include <allocator/allocator.h>
#include <allocator/arena.h>
#include <allocator/failing.h>

cuno_test("fails from the first allocation when the index is zero") {
    FailingAllocator failing;
    failing_allocator_init(&failing, heap_allocator(), 0);
    Allocator a = failing_allocator_interface(&failing);

    cuno_check_eq(allocator_alloc(a, 16, 8), nullptr);
    cuno_check_eq(failing.alloc_count, 0);
}

cuno_test("succeeds until the index then fails") {
    FailingAllocator failing;
    failing_allocator_init(&failing, heap_allocator(), 2);
    Allocator a = failing_allocator_interface(&failing);

    void *p = allocator_alloc(a, 16, 8);
    void *q = allocator_alloc(a, 16, 8);
    cuno_require_ne(p, nullptr);
    cuno_require_ne(q, nullptr);
    cuno_check_eq(allocator_alloc(a, 16, 8), nullptr);
    cuno_check_eq(failing.alloc_count, 2);

    allocator_free(a, q, 16, 8);
    allocator_free(a, p, 16, 8);
    cuno_check_eq(failing.free_count, 2);
}

cuno_test("growing in place also fails after the index") {
    alignas(16) unsigned char buf[128];
    Arena arena;
    arena_init(&arena, buf, sizeof buf);
    FailingAllocator failing;
    failing_allocator_init(&failing, arena_interface(&arena), 1);
    Allocator a = failing_allocator_interface(&failing);

    void *p = allocator_alloc(a, 16, 8);
    cuno_require_ne(p, nullptr);
    cuno_check(!allocator_resize(a, p, 16, 32, 8));
    cuno_check(allocator_resize(a, p, 16, 8, 8));
}

typedef struct IntList {
    int *items;
    size_t len;
    size_t cap;
} IntList;

static bool int_list_push(IntList *list, Allocator a, int value) {
    if (list->len == list->cap) {
        size_t new_cap = list->cap == 0 ? 2 : list->cap * 2;
        int *items = allocator_realloc(a, list->items, list->cap * sizeof(int),
                                       new_cap * sizeof(int), alignof(int));
        if (items == nullptr) {
            return false;
        }
        list->items = items;
        list->cap = new_cap;
    }
    list->items[list->len++] = value;
    return true;
}

static bool build_squares(Allocator a, int count, int *sum) {
    IntList list = {};
    bool ok = true;
    for (int i = 0; i < count && ok; i++) {
        ok = int_list_push(&list, a, i * i);
    }
    if (ok) {
        *sum = 0;
        for (size_t i = 0; i < list.len; i++) {
            *sum += list.items[i];
        }
    }
    allocator_free(a, list.items, list.cap * sizeof(int), alignof(int));
    return ok;
}

cuno_test("every allocation failure point is handled without leaks") {
    size_t fail_index = 0;
    for (;; fail_index++) {
        FailingAllocator failing;
        failing_allocator_init(&failing, heap_allocator(), fail_index);
        int sum = -1;
        bool ok = build_squares(failing_allocator_interface(&failing), 20, &sum);

        cuno_require_eq(failing.alloc_count, failing.free_count);
        if (ok) {
            cuno_check_eq(sum, 2470);
            break;
        }
        cuno_check_eq(sum, -1);
    }
    cuno_check_eq(fail_index, 5);
}
