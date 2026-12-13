//
//  stdarg_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <stdarg.h>
#include <stddef.h>
#include "asserts.h"


struct Mixed {
    int         i1;
    double      d;
    long long   ll;
    int         i2;
    char*       p;
};


// Reads the arguments 'i1, d, ll, i2, p' through 'ap' into 'out'.
static void read_mixed(va_list ap, struct Mixed* out)
{
    out->i1 = va_arg(ap, int);
    out->d = va_arg(ap, double);
    out->ll = va_arg(ap, long long);
    out->i2 = va_arg(ap, int);
    out->p = va_arg(ap, char*);
}

// Expects the arguments 'i1, d, ll, i2, p'. Checks mixed argument sizes and
// va_copy.
static void mixed_args(struct Mixed* out, struct Mixed* out_copy, int n, ...)
{
    va_list ap, ap2;

    va_start(ap, n);
    va_copy(ap2, ap);

    read_mixed(ap, out);
    read_mixed(ap2, out_copy);

    va_end(ap2);
    va_end(ap);
}

// Sums 'n' int arguments
static int sum_ints(int n, ...)
{
    va_list ap;
    int sum = 0;

    va_start(ap, n);
    while (n-- > 0) {
        sum += va_arg(ap, int);
    }
    va_end(ap);

    return sum;
}

// Skips 'k' int arguments and then expects a double followed by an int. Calling
// this with k = 0 and k = 1 places the double once at an 8 byte aligned and once
// at a 4 byte aligned stack address. va_arg must find it in both cases.
static void shifted_double(int k, ...)
{
    va_list ap;

    va_start(ap, k);
    while (k-- > 0) {
        assert_int_eq(1, va_arg(ap, int));
    }
    assert_double_eq(-1.75, va_arg(ap, double));
    assert_int_eq(99, va_arg(ap, int));
    va_end(ap);
}

// Promoted arguments: char, short -> int; float -> double
static void promoted_args(int n, ...)
{
    va_list ap;

    va_start(ap, n);
    assert_int_eq('a', va_arg(ap, int));
    assert_int_eq(-2, va_arg(ap, int));
    assert_double_eq(0.5, va_arg(ap, double));
    assert_int_eq(42, va_arg(ap, int));
    va_end(ap);
}


void stdarg_test(int argc, char *argv[])
{
    struct Mixed m = {0}, mc = {0};
    char str[] = "x";

    mixed_args(&m, &mc, 5, 7, 3.25, 0x123456789abcdefll, -9, str);
    assert_int_eq(7, m.i1);
    assert_double_eq(3.25, m.d);
    assert_long_long_eq(0x123456789abcdefll, m.ll);
    assert_int_eq(-9, m.i2);
    assert_ptr_eq(str, m.p);

    // va_copy: the copy reads the same values independently
    assert_int_eq(7, mc.i1);
    assert_double_eq(3.25, mc.d);
    assert_long_long_eq(0x123456789abcdefll, mc.ll);
    assert_int_eq(-9, mc.i2);
    assert_ptr_eq(str, mc.p);

    assert_int_eq(0, sum_ints(0));
    assert_int_eq(15, sum_ints(5, 1, 2, 3, 4, 5));

    shifted_double(0, -1.75, 99);
    shifted_double(1, 1, -1.75, 99);

    promoted_args(4, (char)'a', (short)-2, 0.5f, 42);
}
