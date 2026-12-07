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

cuno_test("freeing everything in any order merges back into one region") {
    alignas(16) unsigned char buf[512];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);

    void *a = free_list_allocator_alloc(&list, 24, 8);
    void *b = free_list_allocator_alloc(&list, 40, 16);
    void *c = free_list_allocator_alloc(&list, 8, 8);
    cuno_require_ne(a, nullptr);
    cuno_require_ne(b, nullptr);
    cuno_require_ne(c, nullptr);

    free_list_allocator_free(&list, a);
    free_list_allocator_free(&list, c);
    free_list_allocator_free(&list, b);

    FreeListStats stats = free_list_allocator_stats(&list);
    cuno_check_eq(list.used, 0);
    cuno_check_eq(stats.free_regions, 1);
    cuno_check_eq(stats.largest_free, 512);
}

cuno_test("non adjacent frees stay separate") {
    alignas(16) unsigned char buf[512];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);

    void *a = free_list_allocator_alloc(&list, 32, 8);
    void *b = free_list_allocator_alloc(&list, 32, 8);
    void *c = free_list_allocator_alloc(&list, 32, 8);
    cuno_require_ne(a, nullptr);
    cuno_require_ne(b, nullptr);
    cuno_require_ne(c, nullptr);

    free_list_allocator_free(&list, a);
    cuno_check_eq(free_list_allocator_stats(&list).free_regions, 2);
    free_list_allocator_free(&list, c);
    cuno_check_eq(free_list_allocator_stats(&list).free_regions, 2);
    check_accounting(&list);
}

cuno_test("first fit picks the earliest hole that fits") {
    alignas(16) unsigned char buf[512];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);

    void *small = free_list_allocator_alloc(&list, 16, 8);
    void *guard1 = free_list_allocator_alloc(&list, 16, 8);
    void *large = free_list_allocator_alloc(&list, 64, 8);
    void *guard2 = free_list_allocator_alloc(&list, 16, 8);
    cuno_require_ne(small, nullptr);
    cuno_require_ne(guard1, nullptr);
    cuno_require_ne(large, nullptr);
    cuno_require_ne(guard2, nullptr);

    free_list_allocator_free(&list, small);
    free_list_allocator_free(&list, large);

    cuno_check_eq(free_list_allocator_alloc(&list, 48, 8), large);
    cuno_check_eq(free_list_allocator_alloc(&list, 16, 8), small);
}

cuno_test("external fragmentation blocks a large request") {
    enum { BLOCKS = 16 };
    alignas(16) static unsigned char buf[2048];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);

    void *blocks[BLOCKS];
    for (int i = 0; i < BLOCKS; i++) {
        blocks[i] = free_list_allocator_alloc(&list, 48, 8);
        cuno_require_ne(blocks[i], nullptr);
    }
    void *rest =
        free_list_allocator_alloc(&list, free_list_allocator_stats(&list).largest_free - 32, 8);
    cuno_require_ne(rest, nullptr);

    for (int i = 0; i < BLOCKS; i += 2) {
        free_list_allocator_free(&list, blocks[i]);
    }
    FreeListStats stats = free_list_allocator_stats(&list);
    cuno_check_ge(stats.free_bytes, 256);
    cuno_check_lt(stats.largest_free, 256);
    cuno_check_eq(free_list_allocator_alloc(&list, 256, 8), nullptr);

    for (int i = 1; i < BLOCKS; i += 2) {
        free_list_allocator_free(&list, blocks[i]);
    }
    cuno_check_ne(free_list_allocator_alloc(&list, 256, 8), nullptr);
}

cuno_test("free null does nothing") {
    alignas(16) unsigned char buf[128];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);
    free_list_allocator_free(&list, nullptr);
    cuno_check_eq(free_list_allocator_stats(&list).free_bytes, 128);
}

static uint32_t next_random(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

cuno_test("random operations keep blocks intact and merge back") {
    enum { MAX_LIVE = 64, STEPS = 5000 };
    alignas(64) static unsigned char buf[16384];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);

    unsigned char *live[MAX_LIVE];
    size_t sizes[MAX_LIVE];
    unsigned char tags[MAX_LIVE];
    size_t count = 0;
    uint32_t seed = 99;

    for (int step = 0; step < STEPS; step++) {
        uint32_t r = next_random(&seed);
        bool do_alloc = count == 0 || (count < MAX_LIVE && r % 3 != 0);
        if (do_alloc) {
            size_t size = 1 + r % 300;
            size_t align = (size_t)1 << (next_random(&seed) % 7);
            unsigned char *p = free_list_allocator_alloc(&list, size, align);
            if (p == nullptr) {
                continue;
            }
            cuno_require(align_is_aligned((uintptr_t)p, align));
            tags[count] = (unsigned char)(step & 0xFF);
            memset(p, tags[count], size);
            live[count] = p;
            sizes[count] = size;
            count++;
        } else {
            size_t i = next_random(&seed) % count;
            for (size_t k = 0; k < sizes[i]; k++) {
                cuno_require_eq(live[i][k], tags[i]);
            }
            free_list_allocator_free(&list, live[i]);
            live[i] = live[count - 1];
            sizes[i] = sizes[count - 1];
            tags[i] = tags[count - 1];
            count--;
        }
        check_accounting(&list);
    }

    while (count > 0) {
        count--;
        free_list_allocator_free(&list, live[count]);
    }
    FreeListStats stats = free_list_allocator_stats(&list);
    cuno_check_eq(list.used, 0);
    cuno_check_eq(stats.free_regions, 1);
    cuno_check_eq(stats.largest_free, list.cap);
}
