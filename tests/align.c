#include <cuno/test.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <allocator/align.h>

cuno_test("alignof values are powers of two") {
    cuno_check(align_is_power_of_two(alignof(char)));
    cuno_check(align_is_power_of_two(alignof(int)));
    cuno_check(align_is_power_of_two(alignof(double)));
    cuno_check(align_is_power_of_two(alignof(max_align_t)));
}

cuno_test("variables are aligned to their type") {
    int i = 0;
    double d = 0.0;
    cuno_check(align_is_aligned((uintptr_t)&i, alignof(int)));
    cuno_check(align_is_aligned((uintptr_t)&d, alignof(double)));
}

cuno_test("alignas raises alignment") {
    alignas(64) unsigned char buffer[128];
    cuno_check(align_is_aligned((uintptr_t)buffer, 64));
}

cuno_test("malloc returns max aligned memory") {
    void *p = malloc(1);
    cuno_require_ne(p, nullptr);
    cuno_check(align_is_aligned((uintptr_t)p, alignof(max_align_t)));
    free(p);
}
