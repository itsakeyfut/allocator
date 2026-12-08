#ifndef ALLOCATOR_ARENA_H
#define ALLOCATOR_ARENA_H

#include <allocator/allocator.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Arena {
    unsigned char *buf;
    size_t cap;
    size_t offset;
} Arena;

typedef struct ArenaMark {
    size_t offset;
} ArenaMark;

ALLOCATOR_API void arena_init(Arena *arena, void *buf, size_t cap);
[[nodiscard]] ALLOCATOR_API void *arena_alloc(Arena *arena, size_t size, size_t align);
[[nodiscard]] ALLOCATOR_API void *arena_alloc_array(Arena *arena, size_t count, size_t size,
                                                    size_t align);
ALLOCATOR_API void arena_reset(Arena *arena);
[[nodiscard]] ALLOCATOR_API ArenaMark arena_mark(const Arena *arena);
ALLOCATOR_API void arena_rewind(Arena *arena, ArenaMark mark);
[[nodiscard]] ALLOCATOR_API Allocator arena_interface(Arena *arena);

#define ARENA_NEW(arena, T) ((T *)arena_alloc((arena), sizeof(T), alignof(T)))
#define ARENA_NEW_ARRAY(arena, T, count)                                                           \
    ((T *)arena_alloc_array((arena), (count), sizeof(T), alignof(T)))

#ifdef __cplusplus
}
#endif

#endif
