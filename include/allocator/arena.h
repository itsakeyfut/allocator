#ifndef ALLOCATOR_ARENA_H
#define ALLOCATOR_ARENA_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Arena {
    unsigned char *buf;
    size_t cap;
    size_t offset;
} Arena;

ALLOCATOR_API void arena_init(Arena *arena, void *buf, size_t cap);
[[nodiscard]] ALLOCATOR_API void *arena_alloc(Arena *arena, size_t size, size_t align);
ALLOCATOR_API void arena_reset(Arena *arena);

#ifdef __cplusplus
}
#endif

#endif
