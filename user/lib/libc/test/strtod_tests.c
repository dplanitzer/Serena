//
//  strtod_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include "asserts.h"

// The results are compared as bit patterns. This avoids floating-point constants
// which vbcc doesn't always parse correctly.
static void check_bits(int line, const char* str, uint32_t hi, uint32_t lo)
{
    union { double d; uint32_t w[2]; } u;

    u.d = strtod(str, NULL);
    if (u.w[0] != hi || u.w[1] != lo) {
        Assert(__func__, line, "'%s': %08x%08x vs %08x%08x", str, hi, lo, u.w[0], u.w[1]);
    }
}

static uint32_t float_bits(float f)
{
    union { float f; uint32_t w; } u;

    u.f = f;
    return u.w;
}


void strtod_test(int argc, char *argv[])
{
    #if 0
    union { double d; uint32_t w[2]; } u;
    const char* s;
    char* end;


    // Correct rounding. These are rounded twice with an extended precision FPU
    check_bits(__LINE__, "977627306661156e16", 0x465ed935, 0xe2cc65b1);
    check_bits(__LINE__, "851608825153181e17", 0x4690cb86, 0x9bdbba23);
    check_bits(__LINE__, "966543801837294e18", 0x46c7d3bf, 0xbb0813d3);


    // Hex floats, infinity, nan
    check_bits(__LINE__, "0x1.8p3", 0x40280000, 0);
    check_bits(__LINE__, "-inf", 0xfff00000, 0);
    check_bits(__LINE__, "Infinity", 0x7ff00000, 0);
    u.d = strtod("nan", NULL);
    assert_true(((u.w[0] >> 20) & 0x7ff) == 0x7ff && ((u.w[0] & 0xfffff) != 0 || u.w[1] != 0));


    // End pointers
    s = "";         strtod(s, &end);    assert_ptr_eq(s, end);
    s = "-";        strtod(s, &end);    assert_ptr_eq(s, end);
    s = "1e";       strtod(s, &end);    assert_ptr_eq(s + 1, end);
    s = "  1.5x";   strtod(s, &end);    assert_ptr_eq(s + 5, end);
    s = "0x";       strtod(s, &end);    assert_ptr_eq(s + 1, end);


    // strtof(): infinity isn't a range error. A value slightly above FLT_MAX
    // rounds to FLT_MAX. Overflow and underflow set ERANGE
    errno = 0;
    assert_uint_eq(0x7f800000, float_bits(strtof("inf", NULL)));
    assert_int_eq(0, errno);
    assert_uint_eq(0x7f7fffff, float_bits(strtof("3.4028235e38", NULL)));
    assert_int_eq(0, errno);
    assert_uint_eq(0x7f800000, float_bits(strtof("1e39", NULL)));
    assert_int_eq(ERANGE, errno);
    errno = 0;
    assert_uint_eq(0, float_bits(strtof("1e-50", NULL)));
    assert_int_eq(ERANGE, errno);
    #endif
}
