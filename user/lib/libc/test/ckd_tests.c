//
//  ckd_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <limits.h>
#include <stdckdint.h>
#include <stdint.h>
#include <ext/ckdint.h>
#include "asserts.h"


void ckd_test(int argc, char *argv[])
{
    #if 1
    int i;
    unsigned int u;
    long l;
    unsigned long ul;
    long long ll;
    unsigned long long ull;


    // Typed functions: result and wrapped value on overflow
    assert_false(ckd_int_add(&i, 2, 3));
    assert_int_eq(5, i);
    assert_true(ckd_int_add(&i, INT_MAX, 1));
    assert_int_eq(INT_MIN, i);
    assert_true(ckd_int_sub(&i, INT_MIN, 1));
    assert_int_eq(INT_MAX, i);
    assert_false(ckd_int_mul(&i, -46340, 46340));
    assert_true(ckd_int_mul(&i, 65536, 32768));
    assert_int_eq(INT_MIN, i);
    assert_true(ckd_uint_add(&u, UINT_MAX, 2));
    assert_uint_eq(1, u);
    assert_true(ckd_uint_sub(&u, 1, 2));
    assert_uint_eq(UINT_MAX, u);
    assert_true(ckd_uint_mul(&u, 65536, 65536));
    assert_uint_eq(0, u);
    assert_false(ckd_long_add(&l, -5l, 3l));
    assert_long_eq(-2l, l);
    assert_true(ckd_ulong_mul(&ul, 0x10000ul, 0x10001ul));

    assert_false(ckd_llong_add(&ll, 0x7fffffffll, 1ll));
    assert_long_long_eq(0x80000000ll, ll);
    assert_true(ckd_llong_add(&ll, LLONG_MAX, 1ll));
    assert_long_long_eq(LLONG_MIN, ll);
    assert_true(ckd_llong_sub(&ll, LLONG_MIN, 1ll));
    assert_long_long_eq(LLONG_MAX, ll);
    assert_true(ckd_ullong_add(&ull, ULLONG_MAX, 1ull));
    assert_ulong_long_eq(0ull, ull);
    assert_true(ckd_ullong_sub(&ull, 0ull, 1ull));
    assert_ulong_long_eq(ULLONG_MAX, ull);
    assert_false(ckd_llong_mul(&ll, -3000000000ll, 3000000000ll));
    assert_long_long_eq(-9000000000000000000ll, ll);
    assert_true(ckd_llong_mul(&ll, LLONG_MIN, -1ll));
    assert_long_long_eq(LLONG_MIN, ll);
    assert_true(ckd_ullong_mul(&ull, 0x100000000ull, 0x100000000ull));
    assert_ulong_long_eq(0ull, ull);


    // Generic macros: mixed types, narrow and wide results
    uint8_t u8 = 0;
    int16_t s16 = 0;
    size_t sz;
    assert_true(ckd_add(&u8, -1, 300));             // 299 doesn't fit
    assert_uint_eq(43, u8);
    assert_false(ckd_add(&u8, 200, 55));
    assert_uint_eq(255, u8);
    assert_true(ckd_sub(&u, 5, 7));                 // -2 isn't representable
    assert_uint_eq(UINT_MAX - 1, u);
    assert_false(ckd_sub(&i, 5u, 7u));              // the exact result -2 fits into int
    assert_int_eq(-2, i);
    s16 = 32767;
    assert_true(ckd_add(&s16, s16, 1));             // the result is an operand too
    assert_int_eq(-32768, s16);
    assert_false(ckd_mul(&ull, UINT_MAX, UINT_MAX));    // fits into 64 bits unsigned
    assert_true(ckd_mul(&ll, UINT_MAX, UINT_MAX));      // but not signed
    assert_true(ckd_mul(&sz, (size_t)0x10000, (size_t)0x10000));
    assert_false(ckd_mul(&ull, ULLONG_MAX, 1));
    assert_true(ckd_mul(&ll, ULLONG_MAX, 1));
    assert_long_long_eq(-1ll, ll);
    #endif
}
