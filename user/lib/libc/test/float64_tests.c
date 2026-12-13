//
//  float64_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/13/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "asserts.h"


// 64bit floating-point (double) tests. This test requires an FPU
void float64_test(int argc, char *argv[])
{
    double pi = 3.1415926535;

    // strtod()
    double pi_neg = strtod("-3.1415926535", NULL);

    // printf(%f, %e)
    printf("pi: %.3f, pi_neg: %f\n", pi, pi_neg);
    printf("pi: %e\n", pi);


    // sqrt()
    printf("sqrt(%g) -> %g\n", 64.0, sqrt(64.0));
//    printf("sqrt(%g) -> %g\n", -64.0, sqrt(-64.0));
//    printf("sqrt(+0.0) -> %g, sqrt(-0.0) -> %g\n", sqrt(0.0), sqrt(-0.0));
//    printf("sqrt(nan) -> %g, sqrt(-inf) -> %g\n", sqrt(NAN), sqrt(-INFINITY));


    printf("\n---\n");


    // uint32_t -> double
    volatile uint32_t ui0 = UINT32_MAX;
    double d0 = (double)ui0;
    printf("uint32: %u -> f64: %f\n", ui0, d0);


    // double -> uint32_t
    volatile double d1 = 4294967295.0;
    uint32_t ui2 = (uint32_t)d1;
    printf("f64: %f -> uint32: %u\n", d1, ui2);


    // int32_t -> double
    volatile int32_t i0 = INT32_MAX;
    d0 = (double)i0;
    printf("int32: %d -> f64: %f\n", i0, d0);


    // double -> int32_t
    d1 = 2147483647.0;
    int32_t i2 = (int32_t)d1;
    printf("f64: %f -> int32: %d\n", d1, i2);


    printf("\n---\n");


    // uint64_t -> double
    volatile uint64_t ui3 = 4294968296;
    d0 = (double)ui3;
    printf("uint64: %llu -> f64: %f\n", ui3, d0);


    // int64_t -> double
    volatile int64_t i3 = 4294968296;
    volatile int64_t i4 = -4294968296;
    d0 = (double)i3;
    d1 = (double)i4;
    printf("int64: %lld -> f64: %f;  int64: %lld -> f64: %f\n", i3, d0, i4, d1);


    // double -> uint64_t
    d1 = 4294968296.0;
    uint64_t ui4 = (uint64_t)d1;
    printf("f64: %f -> uint64: %llu\n", d1, ui4);


    // double -> int64_t
    volatile double d2 = 4294968296.0;
    volatile double d3 = -4294968296.0;
    i3 = (int64_t)d2;
    i4 = (int64_t)d3;
    printf("f64: %f -> int64: %lld;  f64: %f -> int64: %lld\n", d2, i3, d3, i4);


    // double -> long long truncates toward zero. volatile keeps the compiler
    // from converting at compile time
    volatile double dv;
    dv = 2.7;
    assert_long_long_eq(2ll, (long long)dv);
    dv = -2.7;
    assert_long_long_eq(-2ll, (long long)dv);
    dv = -0.7;
    assert_long_long_eq(0ll, (long long)dv);
    dv = 4503599627370497.0;       // 2^52 + 1
    assert_long_long_eq(4503599627370497ll, (long long)dv);
    dv = -1e17;
    assert_long_long_eq(-100000000000000000ll, (long long)dv);
    dv = -9223372036854775808.0;   // -2^63
    assert_long_long_eq(LLONG_MIN, (long long)dv);


    // long long -> double. Storing the result in dv rounds it to double precision
    volatile long long lv;
    lv = -9007199254740993ll;      // -(2^53 + 1) rounds to -2^53
    dv = (double)lv;
    assert_double_eq(-9007199254740992.0, dv);
    lv = LLONG_MIN;
    dv = (double)lv;
    assert_double_eq(-9223372036854775808.0, dv);


    // double -> unsigned long long truncates toward zero. volatile keeps the
    // compiler from converting at compile time
    dv = 2.7;
    assert_ulong_long_eq(2ull, (unsigned long long)dv);
    dv = -0.7;
    assert_ulong_long_eq(0ull, (unsigned long long)dv);
    dv = 1e18;
    assert_ulong_long_eq(1000000000000000000ull, (unsigned long long)dv);
    dv = 9223372036854775808.0;    // 2^63
    assert_ulong_long_eq(0x8000000000000000ull, (unsigned long long)dv);
    dv = 18446744073709549568.0;   // largest double < 2^64
    assert_ulong_long_eq(0xFFFFFFFFFFFFF800ull, (unsigned long long)dv);


    // unsigned long long -> double. Storing the result in dv rounds it to double
    // precision
    volatile unsigned long long uv;
    uv = 0xFFFFFFFFFFFFFFFFull;    // rounds to 2^64
    dv = (double)uv;
    // vbcc turns the literal 18446744073709551616.0 (2^64) into 0.0. Calculate 2^64 instead
    assert_double_eq(4294967296.0 * 4294967296.0, dv);
    uv = 9007199254740993ull;      // 2^53 + 1 rounds to 2^53
    dv = (double)uv;
    assert_double_eq(9007199254740992.0, dv);
}
