// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <ext/atomic.h>
#include "asserts.h"


void atomic_test(int argc, char *argv[])
{
    atomic_int val;

    atomic_init(&val, 0);

    assert_int_eq(0, atomic_int_fetch_add(&val, 1));
    assert_int_eq(1, atomic_int_fetch_add(&val, 1));

    assert_int_eq(2, atomic_int_fetch_sub(&val, 1));
    assert_int_eq(1, atomic_int_fetch_sub(&val, 1));
    assert_int_eq(0, atomic_int_load(&val));
}
