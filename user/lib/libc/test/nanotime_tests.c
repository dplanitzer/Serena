//
//  nanotime_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <limits.h>
#include <stdbool.h>
#include <ext/nanotime.h>
#include "asserts.h"

#define assert_nanotime_eq(__sec, __nsec, __ts) \
do { assert_long_eq(__sec, (__ts).tv_sec); assert_long_eq(__nsec, (__ts).tv_nsec); } while (0)


// Note that the limits assume the 32 bit long (and time_t) of the 68k
void nanotime_test(int argc, char *argv[])
{
    nanotime_t a, b, r;
    volatile bool no = false;


    // nanotime_add(): carry, saturation and aliasing
    nanotime_from(&a, 1, 600000000l);
    nanotime_from(&b, 2, 500000000l);
    nanotime_add(&r, &a, &b);
    assert_nanotime_eq(4l, 100000000l, r);

    nanotime_from(&a, LONG_MAX - 1, 600000000l);
    nanotime_from(&b, 1, 0l);
    nanotime_add(&r, &a, &b);
    assert_nanotime_eq(LONG_MAX, 600000000l, r);

    nanotime_from(&b, 1, 400000000l);       // the nanoseconds carry overflows
    nanotime_add(&r, &a, &b);
    assert_nanotime_eq(LONG_MAX, NSEC_PER_SEC - 1l, r);

    nanotime_add(&r, &NANOTIME_INF, &NANOTIME_INF);
    assert_nanotime_eq(LONG_MAX, NSEC_PER_SEC - 1l, r);

    nanotime_from(&a, 1, 900000000l);
    nanotime_add(&a, &a, &a);
    assert_nanotime_eq(3l, 800000000l, a);


    // nanotime_normalize()
    nanotime_from(&a, 5, -1l);
    nanotime_normalize(&a);
    assert_nanotime_eq(4l, 999999999l, a);

    nanotime_from(&a, 5, -2000000001l);
    nanotime_normalize(&a);
    assert_nanotime_eq(2l, 999999999l, a);

    nanotime_from(&a, 1, 2000000000l);
    nanotime_normalize(&a);
    assert_nanotime_eq(3l, 0l, a);

    nanotime_from(&a, 0, -1l);              // underflow
    nanotime_normalize(&a);
    assert_nanotime_eq(0l, 0l, a);

    nanotime_from(&a, 1, -1000000001l);     // the borrow underflows
    nanotime_normalize(&a);
    assert_nanotime_eq(0l, 0l, a);

    nanotime_from(&a, -1, 2000000000l);     // negative seconds are an underflow
    nanotime_normalize(&a);
    assert_nanotime_eq(0l, 0l, a);

    nanotime_from(&a, LONG_MAX, 1000000000l);   // overflow
    nanotime_normalize(&a);
    assert_nanotime_eq(LONG_MAX, NSEC_PER_SEC - 1l, a);


    // nanotime_ms(), nanotime_us(): saturate at LONG_MAX
    nanotime_from(&a, 2147483, 646000000l);
    assert_long_eq(2147483646l, nanotime_ms(&a));
    nanotime_from(&a, 2147483, 999000000l); // the seconds fit but not with the ms
    assert_long_eq(LONG_MAX, nanotime_ms(&a));
    nanotime_from(&a, 2147484, 0l);
    assert_long_eq(LONG_MAX, nanotime_ms(&a));
    assert_long_eq(LONG_MAX, nanotime_ms(&NANOTIME_INF));

    nanotime_from(&a, 2147, 483646000l);
    assert_long_eq(2147483646l, nanotime_us(&a));
    nanotime_from(&a, 2147, 483648000l);
    assert_long_eq(LONG_MAX, nanotime_us(&a));
    nanotime_from(&a, 2148, 0l);
    assert_long_eq(LONG_MAX, nanotime_us(&a));


    // nanotime_from_ms(), nanotime_from_us(): remainder and negative input
    nanotime_from_ms(&a, 1500l);
    assert_nanotime_eq(1l, 500000000l, a);
    nanotime_from_ms(&a, -1l);
    assert_nanotime_eq(0l, 0l, a);

    nanotime_from_us(&a, 2000001l);
    assert_nanotime_eq(2l, 1000l, a);
    nanotime_from_us(&a, -5l);
    assert_nanotime_eq(0l, 0l, a);


    // The multi-statement macros behave like a single statement
    nanotime_from(&a, 7, 8l);
    if (no) nanotime_clear(&a);
    assert_nanotime_eq(7l, 8l, a);

    if (no) nanotime_from(&a, 1, 2l); else nanotime_from(&a, 3, 4l);
    assert_nanotime_eq(3l, 4l, a);
}
