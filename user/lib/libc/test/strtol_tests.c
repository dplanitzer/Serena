//
//  strtol_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 3/5/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <limits.h>
#include <ext/stdlib.h>
#include <string.h>
#include "asserts.h"


void strtol_test(int argc, char *argv[])
{
    // strtol
    assert_long_eq(0xabcd, strtol("0xabcd", NULL, 0));
    assert_long_eq(0177, strtol("0177", NULL, 0));
    assert_long_eq(123, strtol("123", NULL, 0));

    assert_long_eq(0x7fffffff, strtol("7fffffff", NULL, 16));
    assert_long_eq(2147483647, strtol("2147483647", NULL, 10));

    assert_long_eq(0, strtol("0", NULL, 0));
    assert_long_eq(-123, strtol("-123", NULL, 0));
    assert_long_eq(-2147483648, strtol("-2147483648", NULL, 10));

    assert_long_eq(LONG_MAX, strtol("2147483648", NULL, 10));
    assert_long_eq(LONG_MIN, strtol("-2147483649", NULL, 10));
    assert_long_eq(LONG_MAX, strtol("77309411328", NULL, 10));
    assert_long_eq(LONG_MIN, strtol("-77309411329", NULL, 10));


    // strtoul
    assert_ulong_eq(0xabcd, strtoul("0xabcd", NULL, 0));
    assert_ulong_eq(0177, strtoul("0177", NULL, 0));
    assert_ulong_eq(0, strtoul("0877", NULL, 0));      // must detect that 8 is not a valid octal digit and thus parsing needs to stop right after 0
    assert_ulong_eq(123, strtoul("123", NULL, 0));

    assert_ulong_eq(0xffffffff, strtoul("ffffffff", NULL, 16));
    assert_ulong_eq(4294967295, strtoul("4294967295", NULL, 10));

    assert_ulong_eq(0, strtoul("0", NULL, 0));
    assert_ulong_eq(ULONG_MAX, strtoul("4294967296", NULL, 10));
    assert_ulong_eq(ULONG_MAX, strtoul("154618822620", NULL, 10));


    // strtoll: values beyond 32 bits
    assert_long_long_eq(5000000000ll, strtoll("5000000000", NULL, 10));
    assert_long_long_eq(-5000000000ll, strtoll("-5000000000", NULL, 10));
    assert_long_long_eq(LLONG_MAX, strtoll("9223372036854775807", NULL, 10));
    assert_long_long_eq(LLONG_MIN, strtoll("-9223372036854775808", NULL, 10));
    assert_long_long_eq(LLONG_MAX, strtoll("9223372036854775808", NULL, 10));


    // strtoull: values beyond 32 bits
    assert_ulong_long_eq(5000000000ull, strtoull("5000000000", NULL, 10));
    assert_ulong_long_eq(ULLONG_MAX, strtoull("18446744073709551615", NULL, 10));
    assert_ulong_long_eq(ULLONG_MAX, strtoull("18446744073709551616", NULL, 10));


    // str_end
    const char* s;
    char* end;

    s = "0";        assert_long_eq(0, strtol(s, &end, 0));      assert_ptr_eq(s + 1, end);
    s = "0z";       assert_long_eq(0, strtol(s, &end, 8));      assert_ptr_eq(s + 1, end);
    s = "017z";     assert_long_eq(017, strtol(s, &end, 0));    assert_ptr_eq(s + 3, end);
    s = "0xg";      assert_long_eq(0, strtol(s, &end, 0));      assert_ptr_eq(s + 1, end);
    s = "0x";       assert_long_eq(0, strtol(s, &end, 16));     assert_ptr_eq(s + 1, end);
    s = "0b2";      assert_long_eq(0, strtol(s, &end, 0));      assert_ptr_eq(s + 1, end);
    s = "0x1f";     assert_long_eq(0x1f, strtol(s, &end, 0));   assert_ptr_eq(s + 4, end);
    s = " -12a";    assert_long_eq(-12, strtol(s, &end, 10));   assert_ptr_eq(s + 4, end);
    s = " +";       assert_long_eq(0, strtol(s, &end, 10));     assert_ptr_eq(s, end);
    s = "xyz";      assert_long_eq(0, strtol(s, &end, 10));     assert_ptr_eq(s, end);
    s = "12";       assert_long_eq(0, strtol(s, &end, 1));      assert_ptr_eq(s, end);
    s = "0";        assert_ulong_eq(0, strtoul(s, &end, 0));    assert_ptr_eq(s + 1, end);
    s = "0xg";      assert_ulong_eq(0, strtoul(s, &end, 0));    assert_ptr_eq(s + 1, end);
    s = "0";        assert_long_long_eq(0, strtoll(s, &end, 0));    assert_ptr_eq(s + 1, end);
    s = "0xg";      assert_long_long_eq(0, strtoll(s, &end, 0));    assert_ptr_eq(s + 1, end);
    s = "0";        assert_ulong_long_eq(0, strtoull(s, &end, 0));  assert_ptr_eq(s + 1, end);
    s = "0xg";      assert_ulong_long_eq(0, strtoull(s, &end, 0));  assert_ptr_eq(s + 1, end);

    // atoi(), atol(): base 10 without an end pointer
    assert_int_eq(-42, atoi(" -42xyz"));
    assert_int_eq(7, atoi("+7"));
    assert_int_eq(0, atoi("0x1A"));
    assert_int_eq(10, atoi("010"));
    assert_int_eq(0, atoi(""));
    assert_int_eq(0, atoi("-"));
    assert_int_eq(INT_MAX, atoi("2147483647"));
    assert_int_eq(INT_MIN, atoi("-2147483648"));
    assert_int_eq(INT_MAX, atoi("99999999999"));
    assert_int_eq(INT_MIN, atoi("-99999999999"));
    assert_long_eq(-42l, atol("\t-42"));
    assert_long_eq(LONG_MAX, atol("2147483647"));
    assert_long_eq(LONG_MIN, atol("-2147483648"));
    assert_long_long_eq(-42ll, atoll(" -42xyz"));
    assert_long_long_eq(LLONG_MAX, atoll("9223372036854775807"));
    assert_long_long_eq(LLONG_MIN, atoll("-9223372036854775808"));
    assert_long_long_eq(LLONG_MAX, atoll("99999999999999999999"));
    assert_long_long_eq(LLONG_MIN, atoll("-99999999999999999999"));
}
