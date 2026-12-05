#ifndef ALLOCATOR_ALIGN_H
#define ALLOCATOR_ALIGN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

[[nodiscard]] ALLOCATOR_API bool align_is_power_of_two(size_t x);
[[nodiscard]] ALLOCATOR_API bool align_is_aligned(uintptr_t addr, size_t align);
[[nodiscard]] ALLOCATOR_API size_t align_padding(uintptr_t addr, size_t align);

#ifdef __cplusplus
}
#endif

#endif
