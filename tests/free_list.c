#include <cuno/test.h>

#include <stdint.h>
#include <string.h>

#include <allocator/align.h>
#include <allocator/free_list.h>

static void check_accounting(const FreeListAllocator *list) {
    FreeListStats stats = free_list_allocator_stats(list);
    cuno_require_eq(list->used + stats.free_bytes, list->cap);
}

cuno_test("init makes one free region") {
    alignas(16) unsigned char buf[256];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);

    FreeListStats stats = free_list_allocator_stats(&list);
    cuno_check_eq(list.cap, 256);
    cuno_check_eq(list.used, 0);
    cuno_check_eq(stats.free_bytes, 256);
    cuno_check_eq(stats.largest_free, 256);
    cuno_check_eq(stats.free_regions, 1);
}

cuno_test("misaligned backing buffer is trimmed") {
    alignas(16) unsigned char raw[257];
    FreeListAllocator list;
    free_list_allocator_init(&list, raw + 1, 256);
    cuno_check(align_is_aligned((uintptr_t)list.base, alignof(void *)));
    cuno_check_lt(list.cap, 256);
    cuno_check_eq(list.cap % alignof(void *), 0);
}

cuno_test("too small buffer cannot allocate") {
    alignas(16) unsigned char buf[8];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);
    cuno_check_eq(list.cap, 0);
    cuno_check_eq(free_list_allocator_alloc(&list, 1, 1), nullptr);

    free_list_allocator_init(&list, nullptr, 0);
    cuno_check_eq(free_list_allocator_alloc(&list, 1, 1), nullptr);
}

cuno_test("alloc returns aligned memory") {
    alignas(64) static unsigned char buf[1024];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);

    size_t aligns[] = {1, 2, 8, 16, 64};
    for (size_t i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
        void *p = free_list_allocator_alloc(&list, 3, aligns[i]);
        cuno_require_ne(p, nullptr);
        cuno_check(align_is_aligned((uintptr_t)p, aligns[i]));
        memset(p, 0xCD, 3);
    }
    check_accounting(&list);
}

cuno_test("alloc splits the free region") {
    alignas(16) unsigned char buf[256];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);

    cuno_require_ne(free_list_allocator_alloc(&list, 32, 8), nullptr);
    FreeListStats stats = free_list_allocator_stats(&list);
    cuno_check_eq(stats.free_regions, 1);
    cuno_check_eq(stats.free_bytes, 256 - list.used);
    cuno_check_gt(list.used, 32);
}

cuno_test("alloc failure keeps state") {
    alignas(16) unsigned char buf[128];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);
    cuno_require_ne(free_list_allocator_alloc(&list, 16, 8), nullptr);
    size_t used = list.used;

    cuno_check_eq(free_list_allocator_alloc(&list, 1000, 8), nullptr);
    cuno_check_eq(free_list_allocator_alloc(&list, SIZE_MAX, 8), nullptr);
    cuno_check_eq(free_list_allocator_alloc(&list, 0, 8), nullptr);
    cuno_check_eq(list.used, used);
    check_accounting(&list);
}

cuno_test("reset makes everything free again") {
    alignas(16) unsigned char buf[256];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);
    void *first = free_list_allocator_alloc(&list, 32, 8);
    cuno_require_ne(free_list_allocator_alloc(&list, 32, 8), nullptr);

    free_list_allocator_reset(&list);
    cuno_check_eq(list.used, 0);
    cuno_check_eq(free_list_allocator_stats(&list).free_regions, 1);
    cuno_check_eq(free_list_allocator_alloc(&list, 32, 8), first);
}
