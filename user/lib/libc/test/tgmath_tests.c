//
//  tgmath_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <tgmath.h>
#include "asserts.h"


void tgmath_test(int argc, char *argv[])
{
    int n = 0, e = 0, q = 0;

    // Function selection by argument types. The result type is the type of the
    // selected function on vbcc (see tgmath.h)
    assert_int_eq(sizeof(float), sizeof(sqrt(4.0f)));
    assert_int_eq(sizeof(double), sizeof(sqrt(4.0)));
    assert_int_eq(sizeof(double), sizeof(sqrt(4)));
    assert_int_eq(sizeof(double), sizeof(sqrt((char)4)));
    assert_int_eq(sizeof(float), sizeof(fmax(1.0f, 2.0f)));
    assert_int_eq(sizeof(double), sizeof(fmax(1.0f, 2)));
    assert_int_eq(sizeof(double), sizeof(fmax(1.0f, 2.0)));
    assert_int_eq(sizeof(float), sizeof(fma(1.0f, 2.0f, 3.0f)));
    assert_int_eq(sizeof(double), sizeof(fma(1.0f, 2.0f, 3)));
    assert_int_eq(sizeof(float), sizeof(ldexp(1.0f, 3)));
    assert_int_eq(sizeof(float), sizeof(nexttoward(1.0f, 2.0L)));
    assert_int_eq(sizeof(double), sizeof(nexttoward(1.0, 2.0L)));
    assert_int_eq(sizeof(float), sizeof(frexp(8.0f, &e)));

    // Values
    assert_true(sqrt(4.0f) == 2.0f);
    assert_true(sqrt(4) == 2.0);
    assert_true(fmax(1.0f, 2) == 2.0);
    assert_true(fma(2.0f, 3.0f, 4.0f) == 10.0f);
    assert_true(ldexp(1.0f, 3) == 8.0f);
    assert_true(frexp(8.0f, &e) == 0.5f);
    assert_int_eq(4, e);
    assert_true(remquo(7.0f, 2.0f, &q) == -1.0f);
    assert_int_eq(4, q & 7);
    assert_int_eq(3, ilogb(8.0f));
    assert_long_eq(3, lround(2.5f));

    // Each argument is evaluated exactly once
    assert_true(sqrt((float)(++n)) == 1.0f);
    assert_int_eq(1, n);
    assert_true(pow(2.0f, (float)(++n)) == 4.0f);
    assert_int_eq(2, n);

    // max_align_t
    void* p = malloc(1);
    assert_not_null(p);
    assert_int_eq(0, (uintptr_t)p % __alignof(max_align_t));
    free(p);
}
