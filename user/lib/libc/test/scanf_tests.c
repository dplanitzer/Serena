//
//  scanf_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 3/2/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <limits.h>
#include <ext/stdlib.h>
#include <string.h>
#include "asserts.h"


void scanf_test(int argc, char *argv[])
{
    #if 1
    printf("XXX not yet\n");
    #else
    char ch[8];
    int ival, ival2;
    double dval;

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

    assert_int_eq(1, sscanf("3.1415", "%lf", &dval));
    assert_double_eq(3.1415, dval);

    assert_int_eq(1, sscanf("1e3", "%lf", &dval));
    assert_double_eq(1000.0, dval);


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
    #endif
}
