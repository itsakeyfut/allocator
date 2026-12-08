#include <allocator/free_list.h>

#include <allocator/align.h>

#include <assert.h>
#include <stdckdint.h>
#include <stdint.h>
#include <string.h>

typedef struct FreeNode {
    size_t size;
    unsigned char *next;
} FreeNode;

typedef struct BlockHeader {
    size_t size;
    size_t offset;
} BlockHeader;

static constexpr size_t REGION_ALIGN = alignof(FreeNode) > alignof(BlockHeader)
                                           ? alignof(FreeNode)
                                           : alignof(BlockHeader);

static FreeNode read_node(const unsigned char *at) {
    FreeNode node;
    memcpy(&node, at, sizeof node);
    return node;
}

static void write_node(unsigned char *at, FreeNode node) { memcpy(at, &node, sizeof node); }

static BlockHeader read_header(const unsigned char *at) {
    BlockHeader header;
    memcpy(&header, at, sizeof header);
    return header;
}

static void write_header(unsigned char *at, BlockHeader header) {
    memcpy(at, &header, sizeof header);
}

static bool region_size_for(size_t padding, size_t size, size_t *out) {
    size_t total;
    if (ckd_add(&total, padding, sizeof(BlockHeader)) || ckd_add(&total, total, size)) {
        return false;
    }
    return !ckd_add(out, total, align_padding(total, REGION_ALIGN));
}

void free_list_allocator_init(FreeListAllocator *list, void *buf, size_t cap) {
    assert(list != nullptr);
    assert(buf != nullptr || cap == 0);
    *list = (FreeListAllocator){};

    size_t lead = align_padding((uintptr_t)buf, REGION_ALIGN);
    if (cap < lead) {
        return;
    }
    size_t usable = (cap - lead) / REGION_ALIGN * REGION_ALIGN;
    if (usable < sizeof(FreeNode)) {
        return;
    }

    list->base = (unsigned char *)buf + lead;
    list->cap = usable;
    free_list_allocator_reset(list);
}

void *free_list_allocator_alloc(FreeListAllocator *list, size_t size, size_t align) {
    assert(list != nullptr);
    assert(align_is_power_of_two(align));
    if (size == 0) {
        return nullptr;
    }

    size_t effective_align = align > alignof(BlockHeader) ? align : alignof(BlockHeader);
    unsigned char *prev = nullptr;
    unsigned char *cur = list->head;

    while (cur != nullptr) {
        FreeNode node = read_node(cur);
        size_t padding = align_padding((uintptr_t)cur + sizeof(BlockHeader), effective_align);
        size_t required;
        if (!region_size_for(padding, size, &required) || required > node.size) {
            prev = cur;
            cur = node.next;
            continue;
        }

        unsigned char *next_free = node.next;
        size_t remainder = node.size - required;
        if (remainder >= sizeof(FreeNode)) {
            next_free = cur + required;
            write_node(next_free, (FreeNode){.size = remainder, .next = node.next});
        } else {
            required = node.size;
        }

        if (prev == nullptr) {
            list->head = next_free;
        } else {
            FreeNode p = read_node(prev);
            p.next = next_free;
            write_node(prev, p);
        }

        size_t offset = padding + sizeof(BlockHeader);
        write_header(cur + padding, (BlockHeader){.size = required, .offset = offset});
        list->used += required;
        return cur + offset;
    }
    return nullptr;
}

#ifndef NDEBUG
static bool is_inside_free_region(const FreeListAllocator *list, const unsigned char *p) {
    for (const unsigned char *cur = list->head; cur != nullptr; cur = read_node(cur).next) {
        if (p >= cur && p < cur + read_node(cur).size) {
            return true;
        }
    }
    return false;
}
#endif

void free_list_allocator_free(FreeListAllocator *list, void *ptr) {
    assert(list != nullptr);
    if (ptr == nullptr) {
        return;
    }

    unsigned char *user = ptr;
    assert(user >= list->base + sizeof(BlockHeader) && user < list->base + list->cap);
    assert(!is_inside_free_region(list, user));

    BlockHeader header = read_header(user - sizeof(BlockHeader));
    assert(header.offset >= sizeof(BlockHeader) && header.offset <= (size_t)(user - list->base));
    unsigned char *region = user - header.offset;
    size_t size = header.size;
    assert(size <= list->cap - (size_t)(region - list->base));

    list->used -= size;

    unsigned char *prev = nullptr;
    unsigned char *cur = list->head;
    while (cur != nullptr && cur < region) {
        prev = cur;
        cur = read_node(cur).next;
    }

    FreeNode node = {.size = size, .next = cur};
    if (cur != nullptr && region + size == cur) {
        FreeNode next = read_node(cur);
        node.size += next.size;
        node.next = next.next;
    }

    if (prev == nullptr) {
        list->head = region;
        write_node(region, node);
        return;
    }

    FreeNode before = read_node(prev);
    if (prev + before.size == region) {
        before.size += node.size;
        before.next = node.next;
        write_node(prev, before);
    } else {
        before.next = region;
        write_node(prev, before);
        write_node(region, node);
    }
}

void free_list_allocator_reset(FreeListAllocator *list) {
    assert(list != nullptr);
    list->used = 0;
    if (list->cap == 0) {
        list->head = nullptr;
        return;
    }
    list->head = list->base;
    write_node(list->base, (FreeNode){.size = list->cap, .next = nullptr});
}

FreeListStats free_list_allocator_stats(const FreeListAllocator *list) {
    assert(list != nullptr);
    FreeListStats stats = {};
    for (const unsigned char *cur = list->head; cur != nullptr; cur = read_node(cur).next) {
        FreeNode node = read_node(cur);
        stats.free_bytes += node.size;
        stats.free_regions++;
        if (node.size > stats.largest_free) {
            stats.largest_free = node.size;
        }
    }
    return stats;
}

static void *free_list_vtable_alloc(void *ctx, size_t size, size_t align) {
    return free_list_allocator_alloc(ctx, size, align);
}

static bool free_list_vtable_resize(void *ctx, void *ptr, size_t old_size, size_t new_size,
                                    size_t align) {
    (void)ctx;
    (void)ptr;
    (void)align;
    return new_size <= old_size;
}

static void free_list_vtable_free(void *ctx, void *ptr, size_t size, size_t align) {
    (void)size;
    (void)align;
    free_list_allocator_free(ctx, ptr);
}

static const AllocatorVTable FREE_LIST_VTABLE = {
    .alloc = free_list_vtable_alloc,
    .resize = free_list_vtable_resize,
    .free = free_list_vtable_free,
};

Allocator free_list_allocator_interface(FreeListAllocator *list) {
    assert(list != nullptr);
    return (Allocator){.ctx = list, .vtable = &FREE_LIST_VTABLE};
}

#ifdef CUNO_TEST
#include <cuno/test.h>

cuno_test("region alignment satisfies both node and header") {
    cuno_check_eq(REGION_ALIGN % alignof(FreeNode), 0);
    cuno_check_eq(REGION_ALIGN % alignof(BlockHeader), 0);
    cuno_check_eq(sizeof(BlockHeader) % alignof(BlockHeader), 0);
}

cuno_test("region size includes padding and header and is rounded") {
    size_t required = 0;
    cuno_require(region_size_for(0, 1, &required));
    cuno_check_eq(required, sizeof(BlockHeader) + REGION_ALIGN);
    cuno_require(region_size_for(8, 16, &required));
    cuno_check_eq(required, 8 + sizeof(BlockHeader) + 16);
}

cuno_test("region size overflow is detected") {
    size_t required = 0;
    cuno_check(!region_size_for(0, SIZE_MAX, &required));
    cuno_check(!region_size_for(SIZE_MAX, 1, &required));
}

cuno_test("allocation leaves no free fragment smaller than a node") {
    alignas(16) unsigned char buf[64];
    FreeListAllocator list;
    free_list_allocator_init(&list, buf, sizeof buf);

    void *p = free_list_allocator_alloc(&list, 40, 8);
    cuno_require_ne(p, nullptr);
    cuno_check_eq(list.head, nullptr);
    cuno_check_eq(list.used, 64);
}
#endif
