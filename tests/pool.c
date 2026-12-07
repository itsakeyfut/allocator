#include <cuno/test.h>

#include <stdint.h>
#include <string.h>

#include <allocator/align.h>
#include <allocator/pool.h>

typedef struct Particle {
    float x, y;
    float vx, vy;
    int life;
} Particle;

cuno_test("init computes block count") {
    alignas(16) unsigned char buf[256];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, 32, 16);
    cuno_check_eq(pool.stride, 32);
    cuno_check_eq(pool.block_count, 8);
    cuno_check_eq(pool.free_count, 8);
    cuno_check_eq(pool.blocks, buf);
}

cuno_test("misaligned backing buffer skips leading bytes") {
    alignas(16) unsigned char raw[257];
    PoolAllocator pool;
    pool_allocator_init(&pool, raw + 1, 256, 32, 16);
    cuno_check(align_is_aligned((uintptr_t)pool.blocks, 16));
    cuno_check_eq(pool.blocks, raw + 16);
    cuno_check_eq(pool.block_count, 7);
}

cuno_test("too small buffer has no blocks") {
    alignas(16) unsigned char buf[16];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, 32, 16);
    cuno_check_eq(pool.block_count, 0);
    cuno_check_eq(pool_allocator_alloc(&pool), nullptr);

    pool_allocator_init(&pool, nullptr, 0, 32, 16);
    cuno_check_eq(pool.block_count, 0);
    cuno_check_eq(pool_allocator_alloc(&pool), nullptr);
}

cuno_test("alloc returns aligned blocks in address order") {
    alignas(16) static unsigned char buf[1024];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, sizeof(Particle), alignof(Particle));

    unsigned char *prev = nullptr;
    for (size_t i = 0; i < pool.block_count; i++) {
        unsigned char *p = pool_allocator_alloc(&pool);
        cuno_require_ne(p, nullptr);
        cuno_check(align_is_aligned((uintptr_t)p, alignof(Particle)));
        if (prev != nullptr) {
            cuno_check_eq(p, prev + pool.stride);
        }
        prev = p;
    }
}

cuno_test("alloc fails when exhausted") {
    alignas(16) unsigned char buf[64];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, 16, 16);
    cuno_require_eq(pool.block_count, 4);

    for (int i = 0; i < 4; i++) {
        cuno_require_ne(pool_allocator_alloc(&pool), nullptr);
    }
    cuno_check_eq(pool.free_count, 0);
    cuno_check_eq(pool_allocator_alloc(&pool), nullptr);
}

cuno_test("blocks hold typed objects") {
    alignas(16) static unsigned char buf[1024];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, sizeof(Particle), alignof(Particle));

    Particle *a = pool_allocator_alloc(&pool);
    Particle *b = pool_allocator_alloc(&pool);
    cuno_require_ne(a, nullptr);
    cuno_require_ne(b, nullptr);
    *a = (Particle){ .x = 1.0f, .life = 10 };
    *b = (Particle){ .x = 2.0f, .life = 20 };
    cuno_check_eq(a->life, 10);
    cuno_check_eq(b->life, 20);
}

cuno_test("reset makes every block free") {
    alignas(16) unsigned char buf[64];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, 16, 16);
    void *first = pool_allocator_alloc(&pool);
    cuno_require_ne(pool_allocator_alloc(&pool), nullptr);

    pool_allocator_reset(&pool);
    cuno_check_eq(pool.free_count, pool.block_count);
    cuno_check_eq(pool_allocator_alloc(&pool), first);
}

cuno_test("freed block is reused first") {
    alignas(16) unsigned char buf[128];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, 16, 16);

    void *a = pool_allocator_alloc(&pool);
    void *b = pool_allocator_alloc(&pool);
    cuno_require_ne(a, nullptr);
    cuno_require_ne(b, nullptr);

    pool_allocator_free(&pool, a);
    cuno_check_eq(pool.free_count, pool.block_count - 1);
    cuno_check_eq(pool_allocator_alloc(&pool), a);
}

cuno_test("blocks can be freed in any order") {
    alignas(16) unsigned char buf[64];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, 16, 16);
    cuno_require_eq(pool.block_count, 4);

    void *blocks[4];
    for (int i = 0; i < 4; i++) {
        blocks[i] = pool_allocator_alloc(&pool);
        cuno_require_ne(blocks[i], nullptr);
    }
    pool_allocator_free(&pool, blocks[2]);
    pool_allocator_free(&pool, blocks[0]);
    pool_allocator_free(&pool, blocks[3]);
    pool_allocator_free(&pool, blocks[1]);
    cuno_check_eq(pool.free_count, 4);

    for (int i = 0; i < 4; i++) {
        cuno_check_ne(pool_allocator_alloc(&pool), nullptr);
    }
    cuno_check_eq(pool_allocator_alloc(&pool), nullptr);
}

cuno_test("free null does nothing") {
    alignas(16) unsigned char buf[64];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, 16, 16);
    pool_allocator_free(&pool, nullptr);
    cuno_check_eq(pool.free_count, pool.block_count);
}

static uint32_t next_random(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

cuno_test("random operations keep blocks intact") {
    enum { BLOCK_SIZE = 40, STEPS = 5000 };
    alignas(16) static unsigned char buf[40 * 64];
    PoolAllocator pool;
    pool_allocator_init(&pool, buf, sizeof buf, BLOCK_SIZE, 8);
    cuno_require_eq(pool.block_count, 64);

    unsigned char *live[64];
    unsigned char tags[64];
    size_t count = 0;
    uint32_t seed = 7;

    for (int step = 0; step < STEPS; step++) {
        uint32_t r = next_random(&seed);
        bool do_alloc = count == 0 || (count < pool.block_count && r % 2 == 0);
        if (do_alloc) {
            unsigned char *p = pool_allocator_alloc(&pool);
            cuno_require_ne(p, nullptr);
            tags[count] = (unsigned char)(step & 0xFF);
            memset(p, tags[count], BLOCK_SIZE);
            live[count++] = p;
        } else {
            size_t i = next_random(&seed) % count;
            for (size_t k = 0; k < BLOCK_SIZE; k++) {
                cuno_require_eq(live[i][k], tags[i]);
            }
            pool_allocator_free(&pool, live[i]);
            live[i] = live[count - 1];
            tags[i] = tags[count - 1];
            count--;
        }
        cuno_require_eq(pool.free_count, pool.block_count - count);
    }
}
