//
//  bit_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <limits.h>
#include <stdbool.h>
#include <ext/bit.h>
#include "asserts.h"


// Note that the unsigned long values assume the 32 bit long of the 68k
void bit_test(int argc, char *argv[])
{
    // ispow2
    assert_false(ispow2_ul(0ul));
    assert_true(ispow2_ul(1ul));
    assert_false(ispow2_ul(6ul));
    assert_true(ispow2_ul(0x80000000ul));
    assert_false(ispow2_ul(ULONG_MAX));
    assert_true(ispow2_ull(0x8000000000000000ull));
    assert_false(ispow2_ull(0x8000000000000001ull));


    // log2_ceil: rounded up, 0 for n <= 1, the type width beyond the largest
    // power of 2 of the type
    assert_uint_eq(0, log2_ceil_ul(0ul));
    assert_uint_eq(0, log2_ceil_ul(1ul));
    assert_uint_eq(1, log2_ceil_ul(2ul));
    assert_uint_eq(2, log2_ceil_ul(3ul));
    assert_uint_eq(31, log2_ceil_ul(0x80000000ul));
    assert_uint_eq(32, log2_ceil_ul(0x80000001ul));
    assert_uint_eq(32, log2_ceil_ul(ULONG_MAX));

    assert_uint_eq(0, log2_ceil_ull(1ull));
    assert_uint_eq(32, log2_ceil_ull(0x100000000ull));
    assert_uint_eq(33, log2_ceil_ull(0x100000001ull));
    assert_uint_eq(63, log2_ceil_ull(0x8000000000000000ull));
    assert_uint_eq(64, log2_ceil_ull(0x8000000000000001ull));
    assert_uint_eq(64, log2_ceil_ull(ULLONG_MAX));

    // The macro argument is an expression
    assert_uint_eq(2, log2_ceil_sz(1 + 2));


    // pow2_ceil: 1 for 0, 0 if the power of 2 doesn't fit into the type
    assert_ulong_eq(1ul, pow2_ceil_ul(0ul));
    assert_ulong_eq(1ul, pow2_ceil_ul(1ul));
    assert_ulong_eq(4ul, pow2_ceil_ul(3ul));
    assert_ulong_eq(0x80000000ul, pow2_ceil_ul(0x40000001ul));
    assert_ulong_eq(0x80000000ul, pow2_ceil_ul(0x80000000ul));
    assert_ulong_eq(0ul, pow2_ceil_ul(0x80000001ul));
    assert_ulong_eq(0ul, pow2_ceil_ul(ULONG_MAX));

    assert_ulong_long_eq(1ull, pow2_ceil_ull(0ull));
    assert_ulong_long_eq(0x200000000ull, pow2_ceil_ull(0x100000001ull));
    assert_ulong_long_eq(0x8000000000000000ull, pow2_ceil_ull(0x8000000000000000ull));
    assert_ulong_long_eq(0ull, pow2_ceil_ull(0x8000000000000001ull));
    assert_ulong_long_eq(0ull, pow2_ceil_ull(ULLONG_MAX));
}
