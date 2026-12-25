// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <limits.h>
#include <stdbool.h>
#include <ext/string.h>
#include "asserts.h"


static bool str_equ(const char * _Nonnull lhs, const char * _Nonnull rhs)
{
    while (*lhs == *rhs) {
        if (*lhs == '\0') {
            return true;
        }
        lhs++; rhs++;
    }

    return false;
}


// Checks strlen() for all 4 alignments and lengths up to MAX_LEN. The string is
// surrounded by 0 bytes in front and by non-0 bytes after the terminating NUL.
// strlen() checks bytes in groups and treats 0x01 and bytes >= 0x80 specially.
static void test_strlen(void)
{
    static const unsigned char fill[] = {0x01, 'a', 0x7f, 0x80, 0x81, 0xff};
    const size_t MAX_LEN = 40;
    static char buf[56];

    for (size_t f = 0; f < sizeof(fill); f++) {
        for (size_t offset = 4; offset < 8; offset++) {
            for (size_t len = 0; len <= MAX_LEN; len++) {
                memset(buf, 0, offset);
                memset(&buf[offset], fill[f], sizeof(buf) - offset);
                buf[offset + len] = '\0';
                assert_size_eq(len, strlen(&buf[offset]));
            }
        }
    }
}

void str_test(int argc, char *argv[])
{
    char buf_8[8];

    // strlen
    assert_int_eq(0, strlen(""));
    assert_int_eq(3, strlen("foo"));
    assert_int_eq(6, strlen("foobar"));
    test_strlen();


    // strcpy
    assert_ptr_eq(buf_8, strcpy(buf_8, ""));
    assert_true(str_equ(buf_8, ""));
    assert_ptr_eq(buf_8, strcpy(buf_8, "hello"));
    assert_true(str_equ(buf_8, "hello"));

    // strcpy_x
    assert_ptr_eq(&buf_8[0], strcpy_x(buf_8, ""));
    assert_true(str_equ(buf_8, ""));
    assert_ptr_eq(&buf_8[5], strcpy_x(buf_8, "hello"));
    assert_true(str_equ(buf_8, "hello"));


    // strcat
    buf_8[0] = '\0';
    assert_ptr_eq(buf_8, strcat(buf_8, ""));
    assert_true(str_equ(buf_8, ""));
    buf_8[0] = '1'; buf_8[1] = '\0';
    assert_ptr_eq(buf_8, strcat(buf_8, "hello"));
    assert_true(str_equ(buf_8, "1hello"));

    // strcat_x
    buf_8[0] = '\0';
    assert_ptr_eq(&buf_8[0], strcat_x(buf_8, ""));
    assert_true(str_equ(buf_8, ""));
    buf_8[0] = '1'; buf_8[1] = '\0';
    assert_ptr_eq(&buf_8[6], strcat_x(buf_8, "hello"));
    assert_true(str_equ(buf_8, "1hello"));
    buf_8[0] = '1'; buf_8[1] = '\0';
    assert_ptr_eq(&buf_8[1], strcat_x(buf_8, ""));
    assert_true(str_equ(buf_8, "1"));


    // strcmp
    assert_int_eq(0, strcmp("", ""));
    assert_int_eq(0, strcmp("abc", "abc"));
    assert_int_eq(-1, strcmp("abc", "abcd"));
    assert_int_eq(1, strcmp("abcd", "abc"));
    assert_int_eq(-1, strcmp("a", "b"));
    assert_int_eq(1, strcmp("b", "a"));


    // strchr
    strcpy(buf_8, "hello");
    assert_ptr_eq(&buf_8[0], strchr(buf_8, 'h'));
    assert_ptr_eq(&buf_8[2], strchr(buf_8, 'l'));
    assert_ptr_eq(&buf_8[5], strchr(buf_8, '\0'));
    assert_ptr_eq(NULL, strchr(buf_8, 'x'));


    // strrchr
    strcpy(buf_8, "hello");
    assert_ptr_eq(&buf_8[0], strrchr(buf_8, 'h'));
    assert_ptr_eq(&buf_8[3], strrchr(buf_8, 'l'));
    assert_ptr_eq(&buf_8[5], strrchr(buf_8, '\0'));
    assert_ptr_eq(NULL, strrchr(buf_8, 'x'));
}
