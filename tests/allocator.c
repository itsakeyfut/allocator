/* An integration test: it uses the library as a package that depends on
 * it would, through its public header alone. */
#include <cuno/test.h>

#include <allocator/allocator.h>

cuno_test(add_is_public) { cuno_check_eq(allocator_add(2, 3), 5); }
