// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <stdint.h>
#include <string.h>
#include <ext/stdio.h>
#include "asserts.h"

// Formats the arguments with snprintf() and compares the result with 'expected'
#define assert_fmt_eq(expected, ...) do { \
    snprintf(buf, sizeof(buf), __VA_ARGS__); \
    if (strcmp(buf, (expected)) != 0) { \
        Assert(__func__, __LINE__, "'%s' vs '%s'", (expected), buf); \
    } \
} while(0)


static void printf_int_test(void)
{
    char buf[32];

    // Plain integers. 655360 is the first value whose division by 10 needs 32 bits
    assert_fmt_eq("0", "%d", 0);
    assert_fmt_eq("-1", "%d", -1);
    assert_fmt_eq("65535 65536", "%d %u", 65535, 65536);
    assert_fmt_eq("655359 655360", "%d %u", 655359, 655360);
    assert_fmt_eq("2147483647", "%d", INT32_MAX);
    assert_fmt_eq("-2147483648", "%d", INT32_MIN);
    assert_fmt_eq("4294967295", "%u", UINT32_MAX);
    assert_fmt_eq("[1234|ff|FF|17]", "[%d|%x|%X|%o]", 1234, 255, 255, 15);
    assert_fmt_eq("+5| 5|005|  5|5  |", "%+d|% d|%03d|%3d|%-3d|", 5, 5, 5, 5, 5);
    assert_int_eq(5, snprintf(buf, 3, "%d", -1234));
    assert_int_eq(0, strcmp(buf, "-1"));
}

void printf_test(int argc, char *argv[])
{
    char buf[32];


    // snprintf() returns the length of the complete output and truncates
    assert_int_eq(5, snprintf(buf, 4, "hello"));
    assert_int_eq(0, strcmp(buf, "hel"));
    assert_int_eq(11, snprintf(buf, 4, "%d-%s", 12345, "abcde"));
    assert_int_eq(0, strcmp(buf, "123"));
    assert_int_eq(5, snprintf(NULL, 0, "%d", 12345));


    printf_int_test();


    // An incomplete conversion at the end of the format string
    assert_int_eq(2, snprintf(buf, sizeof(buf), "ab%"));
    assert_int_eq(0, strcmp(buf, "ab"));


    // %.Ns doesn't need a NUL terminated array. A NULL string prints "(null)"
    static const char arr[3] = {'x', 'y', 'z'};
    assert_int_eq(3, snprintf(buf, sizeof(buf), "%.3s", arr));
    assert_int_eq(0, strcmp(buf, "xyz"));
    assert_int_eq(6, snprintf(buf, sizeof(buf), "%s", (char*)NULL));
    assert_int_eq(0, strcmp(buf, "(null)"));


    // A write error returns a negative value and sets the error indicator.
    // Padding doesn't loop forever when a write fails
    static char store[4];
    FILE_Memory mem;
    mem.base = store;
    mem.initialEof = 0;
    mem.initialCapacity = sizeof(store);
    mem.maximumCapacity = sizeof(store);
    mem.options = 0;

    FILE* fp = fopen_memory(&mem, "w");
    assert_not_null(fp);
    assert_true(fprintf(fp, "%10d", 1) < 0);
    assert_true(ferror(fp));
    fclose(fp);


    // Formatting: justification, flags, precision, '*'
    assert_fmt_eq("[  a][b  ]", "[%3c][%-3c]", 'a', 'b');
    assert_fmt_eq("[   ab][cd   ]", "[%5s][%-5s]", "ab", "cd");
    assert_fmt_eq("0|0|010", "%#x|%#o|%#o", 0, 0, 8);
    assert_fmt_eq("010", "%#.3o", 8);
    assert_fmt_eq("[][]", "[%.0o][%.0d]", 0, 0);
    assert_fmt_eq("[     ]", "[%5.0d]", 0);
    assert_fmt_eq("[   12345]", "[%8.2x]", 0x12345);
    assert_fmt_eq("[7   ][7]", "[%*d][%.*d]", -4, 7, -1, 7);
    assert_fmt_eq("0b101", "%#b", 5);
}


// Floating point formats. Separate from printf_test() because these tests need a FPU
// that implements all instructions that the compiler generates
void printf_fp_test(int argc, char *argv[])
{
    char buf[32];


    // Infinity and NaN
    // Note that vbcc replaces x / x with 1.0, even if x is volatile
    volatile double zero = 0.0;
    volatile double zero2 = 0.0;
    snprintf(buf, sizeof(buf), "%f", 1.0 / zero);
    assert_int_eq(0, strcmp(buf, "inf"));
    snprintf(buf, sizeof(buf), "%e", -1.0 / zero);
    assert_int_eq(0, strcmp(buf, "-inf"));
    snprintf(buf, sizeof(buf), "%G", zero / zero2);
    assert_true(strcmp(buf, "NAN") == 0 || strcmp(buf, "-NAN") == 0);


    // Formatting: justification, flags, precision
    assert_fmt_eq("+1.5| 2.5", "%+.1f|% .1f", 1.5, 2.5);
    assert_fmt_eq("[0003.1]", "[%06.1f]", 3.14);
    assert_fmt_eq("[3.1   ]", "[%-6.1f]", 3.14);
    assert_fmt_eq("1.500000", "%F", 1.5);


    // %a/%A: exact digits, rounding, '#', width, denormals
    union { uint32_t w[2]; double d; } denorm;
    denorm.w[0] = 0;
    denorm.w[1] = 1;    // smallest denormal: 2^-1074
    assert_fmt_eq("0x1p+0|0x1p-1", "%a|%a", 1.0, 0.5);
    assert_fmt_eq("0X1.FEP+7", "%A", 255.0);
    assert_fmt_eq("-0x0p+0", "%a", -zero);     // -0.0 computed at runtime
    assert_fmt_eq("0x1.5555555555555p-2", "%a", 1.0 / 3.0);
    assert_fmt_eq("0x1.5p-2", "%.1a", 1.0 / 3.0);
    assert_fmt_eq("0x2p+0", "%.0a", 1.5);
    assert_fmt_eq("0x1.p+0", "%#.0a", 1.0);
    assert_fmt_eq("0x1.000000000000000p+0", "%.15a", 1.0);
    assert_fmt_eq("[      0x1p+0]", "[%12a]", 1.0);
    assert_fmt_eq("0x00000001p+0", "%013a", 1.0);
    assert_fmt_eq("0x1p-1074", "%a", denorm.d);
    assert_fmt_eq("0x0.00p+0", "%.2a", 0.0);
}
