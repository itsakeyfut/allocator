#include <allocator/align.h>

#include <assert.h>

bool align_is_power_of_two(size_t x) { return x != 0 && (x & (x - 1)) == 0; }

bool align_is_aligned(uintptr_t addr, size_t align) {
    assert(align_is_power_of_two(align));
    return (addr & (align - 1)) == 0;
}

size_t align_padding(uintptr_t addr, size_t align) {
    assert(align_is_power_of_two(align));
    size_t remainder = (size_t)(addr & (align - 1));
    return remainder == 0 ? 0 : align - remainder;
}

#ifdef CUNO_TEST
#include <cuno/test.h>

cuno_test("power of two accepts powers") {
    cuno_check(align_is_power_of_two(1));
    cuno_check(align_is_power_of_two(2));
    cuno_check(align_is_power_of_two(8));
    cuno_check(align_is_power_of_two(4096));
    cuno_check(align_is_power_of_two(SIZE_MAX / 2 + 1));
}

cuno_test("power of two rejects others") {
    cuno_check(!align_is_power_of_two(0));
    cuno_check(!align_is_power_of_two(3));
    cuno_check(!align_is_power_of_two(6));
    cuno_check(!align_is_power_of_two(4095));
    cuno_check(!align_is_power_of_two(SIZE_MAX));
}

cuno_test("is aligned checks multiples") {
    cuno_check(align_is_aligned(0, 8));
    cuno_check(align_is_aligned(0x1008, 8));
    cuno_check(!align_is_aligned(0x1003, 8));
    cuno_check(align_is_aligned(0x1003, 1));
}

cuno_test("padding reaches next boundary") {
    cuno_check_eq(align_padding(0x1003, 8), 5);
    cuno_check_eq(align_padding(0x1001, 4), 3);
    cuno_check_eq(align_padding(0x1007, 8), 1);
}

cuno_test("padding is zero when aligned") {
    cuno_check_eq(align_padding(0, 16), 0);
    cuno_check_eq(align_padding(0x1000, 4096), 0);
    cuno_check_eq(align_padding(0x1003, 1), 0);
}

cuno_test("padding does not overflow near the top") {
    cuno_check_eq(align_padding(UINTPTR_MAX, 2), 1);
    cuno_check_eq(align_padding(UINTPTR_MAX - 6, 8), 7);
}

#endif