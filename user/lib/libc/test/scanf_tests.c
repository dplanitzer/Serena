// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <ext/stdlib.h>
#include <ext/stdio.h>
#include "asserts.h"


void scanf_test(int argc, char *argv[])
{
    char ch[8];
    int ival, ival2;

    assert_int_eq(0, sscanf("hello", "hello"));
    assert_int_eq(0, sscanf("hello", ""));
    assert_int_eq(EOF, sscanf("", "hello"));

    assert_int_eq(0, sscanf("hello world", "hello world"));
    assert_int_eq(0, sscanf("hello   \t\n\r\v world", "hello world"));
    assert_int_eq(0, sscanf("hello   \t\n world", "hello \t\n\r\v world"));

    assert_int_eq(1, sscanf("\t world", " %c", &ch[0]));
    assert_char_eq('w', ch[0]);

    assert_int_eq(1, sscanf("\t world", " %2c", ch));
    assert_char_eq('w', ch[0]);
    assert_char_eq('o', ch[1]);

    assert_int_eq(1, sscanf("\t world", "%2s", ch));
    assert_char_eq('w', ch[0]);
    assert_char_eq('o', ch[1]);
    assert_char_eq('\0', ch[2]);

    assert_int_eq(1, sscanf("\t wo  ", "%s", ch));
    assert_char_eq('w', ch[0]);
    assert_char_eq('o', ch[1]);
    assert_char_eq('\0', ch[2]);

    assert_int_eq(1, sscanf(" 12hello", "%[0-9 ]hello", ch));
    assert_char_eq(' ', ch[0]);
    assert_char_eq('1', ch[1]);
    assert_char_eq('2', ch[2]);
    assert_char_eq('\0', ch[3]);

    assert_int_eq(1, sscanf("a1 ", "%[a1 ]hello", ch));
    assert_char_eq('a', ch[0]);
    assert_char_eq('1', ch[1]);
    assert_char_eq(' ', ch[2]);
    assert_char_eq('\0', ch[3]);

    assert_int_eq(1, sscanf("bc", "%[^a]hello", ch));
    assert_char_eq('b', ch[0]);
    assert_char_eq('c', ch[1]);
    assert_char_eq('\0', ch[2]);

    assert_int_eq(2, sscanf("-123:  243", "%d:%d", &ival, &ival2));
    assert_int_eq(-123, ival);
    assert_int_eq(243, ival2);

    assert_int_eq(1, sscanf("0b111", "%i", &ival));
    assert_int_eq(7, ival);
    assert_int_eq(1, sscanf("0xabc", "%i", &ival));
    assert_int_eq(0xabc, ival);
    assert_int_eq(1, sscanf("0777", "%i", &ival));
    assert_int_eq(0777, ival);
    assert_int_eq(1, sscanf("0877", "%i", &ival));   // parsing needs to stop after 0
    assert_int_eq(0, ival);


    // Suppressed conversions don't consume an argument
    char buf[96];
    assert_int_eq(1, sscanf("a 5", "%*c %d", &ival));
    assert_int_eq(5, ival);
    assert_int_eq(1, sscanf("ab cd", "%*s %s", buf));
    assert_int_eq(0, strcmp(buf, "cd"));
    assert_int_eq(1, sscanf("abc12", "%*[a-z]%d", &ival));
    assert_int_eq(12, ival);


    // Bytes >= 0x80 (UTF-8) and 0xff. A scanset range up to 0xff doesn't hang
    assert_int_eq(1, sscanf("\xc3\xa9x\n", "%[^\n]", buf));
    assert_int_eq(0, strcmp(buf, "\xc3\xa9x"));
    assert_int_eq(1, sscanf("a\xff" "b c", "%s", buf));
    assert_int_eq(0, strcmp(buf, "a\xff" "b"));
    assert_int_eq(1, sscanf("ab", "%[\x01-\xff]", buf));
    assert_int_eq(0, strcmp(buf, "ab"));


    // A number with more digits than the digit buffer holds
    memset(buf, '0', 90);
    buf[90] = '7';
    buf[91] = '\0';
    assert_int_eq(1, sscanf(buf, "%d", &ival));
    assert_int_eq(7, ival);


    // %x with a leading 0 but without a 0x prefix. The field width counts the
    // characters consumed
    assert_int_eq(1, sscanf("012", "%x", &ival));
    assert_int_eq(0x12, ival);
    assert_int_eq(1, sscanf("0 ", "%x", &ival));
    assert_int_eq(0, ival);
    assert_int_eq(2, sscanf("0x123", "%3x%d", &ival, &ival2));
    assert_int_eq(1, ival);
    assert_int_eq(23, ival2);


    // %ld, %lu, %lx store a long
    long lval = 0;
    unsigned long ulval = 0;
    assert_int_eq(1, sscanf("-123456", "%ld", &lval));
    assert_long_eq(-123456l, lval);
    assert_int_eq(1, sscanf("ff", "%lx", &ulval));
    assert_ulong_eq(255ul, ulval);


    // Return value: 0 for an early matching failure, EOF for an input failure
    // before the first conversion
    char buf2[16];
    float fval;
    assert_int_eq(0, sscanf("abc 12", "%d %s", &ival, buf));
    assert_int_eq(0, sscanf("-", "%d", &ival));
    assert_int_eq(0, sscanf("x", "%[0-9]", buf));
    assert_int_eq(EOF, sscanf("", "%d", &ival));
    assert_int_eq(EOF, sscanf("   ", "%d", &ival));
    assert_int_eq(0, siscanf("1.5", "%f", &fval));      // no floating point with siscanf()


    // %s leaves the character that ends it unread. %n at the end of the input
    assert_int_eq(2, sscanf("abcd", "%2s%s", buf, buf2));
    assert_int_eq(0, strcmp(buf, "ab"));
    assert_int_eq(0, strcmp(buf2, "cd"));
    assert_int_eq(1, sscanf("ab cd", "%s%n", buf, &ival));
    assert_int_eq(2, ival);
    assert_int_eq(1, sscanf("12", "%d%n", &ival, &ival2));
    assert_int_eq(2, ival2);
    assert_int_eq(1, sscanf(" %5", "%%%d", &ival));
    assert_int_eq(5, ival);


    // A literal that doesn't match remains unread. A matching failure isn't a
    // stream error. Reaching the end of the input sets the EOF indicator
    static char text[] = "1x2";
    FILE_Memory mem;
    mem.base = text;
    mem.initialCapacity = 3;
    mem.maximumCapacity = 3;
    mem.initialEof = 3;
    mem.options = 0;
    FILE* fp = fopen_memory(&mem, "r");
    assert_not_null(fp);
    assert_int_eq(1, fscanf(fp, "%dy", &ival));
    assert_int_eq('x', fgetc(fp));
    assert_int_eq(1, fscanf(fp, "%d", &ival));
    assert_int_eq(2, ival);
    assert_false(ferror(fp));
    assert_true(feof(fp));
    fclose(fp);
}


// Floating point formats. Separate from scanf_test() because these tests need a FPU
// that implements all instructions that the compiler generates
void scanf_fp_test(int argc, char *argv[])
{
    char buf[96];
    int ival;
    double dval;

    assert_int_eq(1, sscanf("3.1415", "%lf", &dval));
    assert_double_eq(3.1415, dval);

    assert_int_eq(1, sscanf("1e3", "%lf", &dval));
    assert_double_eq(1000.0, dval);


    // Floating point: all of a, e, f, g accept the strtod() format
    union { double d; uint32_t w[2]; } u;
    assert_int_eq(1, sscanf("0x1.8p3", "%lf", &dval));
    assert_double_eq(12.0, dval);
    assert_int_eq(1, sscanf("1.5", "%la", &dval));
    assert_double_eq(1.5, dval);
    assert_int_eq(1, sscanf("infinity x", "%lf%n", &u.d, &ival));
    assert_int_eq(8, ival);
    assert_uint_eq(0x7ff00000, u.w[0]);
    assert_int_eq(1, sscanf("-nan(123)", "%lf%n", &u.d, &ival));
    assert_int_eq(9, ival);
    assert_int_eq(0, sscanf("1e", "%lf", &dval));
    assert_int_eq(0, sscanf("100ergs", "%lf", &dval));     // C99 7.19.6.2p24
    assert_int_eq(0, sscanf(".", "%lf", &dval));
    assert_int_eq(2, sscanf("12345", "%3lf%d", &dval, &ival));
    assert_double_eq(123.0, dval);
    assert_int_eq(45, ival);

    // More digits than the digit buffer holds: 0.<80 zeros>15e82 == 1.5
    strcpy(buf, "0.");
    memset(&buf[2], '0', 80);
    strcpy(&buf[82], "15e82");
    assert_int_eq(1, sscanf(buf, "%lf", &dval));
    assert_double_eq(1.5, dval);
}
