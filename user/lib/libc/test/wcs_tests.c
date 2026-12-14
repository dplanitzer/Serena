//
//  wcs_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "asserts.h"

// Wide strings are built as arrays because of vbcc's handling of L"" literals.
// "aé€" = "aé€"
static const wchar_t gAEE[] = {'a', 0xe9, 0x20ac, 0};
static const wchar_t gHello[] = {'h', 'e', 'l', 'l', 'o', 0};
static const wchar_t gWorld[] = {'w', 'o', 'r', 'l', 'd', 0};


void wcs_test(int argc, char *argv[])
{
    #if 1
    printf("XXX not yet\n");
    #else
    wchar_t w[16];
    wchar_t* p;
    char buf[32];


    // Wide string functions
    assert_size_eq(3, wcslen(gAEE));
    assert_size_eq(0, wcslen(&gAEE[3]));
    wcscpy(w, gHello);
    assert_int_eq(0, wcscmp(w, gHello));
    wcscat(w, gWorld);
    assert_size_eq(10, wcslen(w));
    assert_ptr_eq(&w[5], wcsstr(w, gWorld));
    assert_ptr_eq(&w[2], wcschr(w, 'l'));
    assert_ptr_eq(&w[8], wcsrchr(w, 'l'));
    assert_null(wcschr(w, 0x20ac));
    assert_ptr_eq(&w[10], wcschr(w, 0));
    assert_int_eq(-1, wcscmp(gHello, gWorld));
    assert_int_eq(1, wcscmp(gAEE, gHello));      // 0xe9 > 'h'
    assert_int_eq(0, wcsncmp(w, gHello, 5));
    wcsncpy(w, gAEE, 6);
    assert_uint_eq(0, w[5]);
    assert_int_eq(0, wcscmp(w, gAEE));
    wcsncat(w, gHello, 2);
    assert_size_eq(5, wcslen(w));
    assert_size_eq(0, wcsspn(gAEE, gHello));      // 'a' isn't in "hello"
    assert_size_eq(1, wcsspn(&gWorld[1], gHello)); // 'o' is in "hello", 'r' isn't
    assert_size_eq(2, wcscspn(gHello, gWorld));   // 'l' is in "world"
    assert_ptr_eq(&gHello[2], wcspbrk(gHello, gWorld));
    wmemset(w, 0x20ac, 3);
    assert_ptr_eq(&w[0], wmemchr(w, 0x20ac, 3));
    assert_null(wmemchr(w, 0xe9, 3));
    assert_int_eq(0, wmemcmp(w, &w[1], 2));
    wmemcpy(w, gHello, 6);
    wmemmove(&w[1], w, 5);
    assert_uint_eq('h', w[1]);
    assert_size_eq(3, wcsxfrm(w, gAEE, 16));
    assert_int_eq(0, wcscoll(w, gAEE));

    // wcstok()
    static const wchar_t gSeps[] = {' ', ',', 0};
    static const wchar_t gList[] = {' ', 'a', ',', 'b', 'c', ' ', ' ', 0};
    wchar_t* state;
    wcscpy(w, gList);
    p = wcstok(w, gSeps, &state);
    assert_ptr_eq(&w[1], p);
    p = wcstok(NULL, gSeps, &state);
    assert_ptr_eq(&w[3], p);
    assert_size_eq(2, wcslen(p));
    assert_null(wcstok(NULL, gSeps, &state));


    // printf() %lc and %ls write UTF-8. The precision of %ls is a byte count and
    // doesn't split a character. The width counts bytes
    assert_int_eq(6, snprintf(buf, sizeof(buf), "%ls", gAEE));
    assert_int_eq(0, strcmp(buf, "a\xc3\xa9\xe2\x82\xac"));
    assert_int_eq(3, snprintf(buf, sizeof(buf), "%.5ls", gAEE));
    assert_int_eq(0, strcmp(buf, "a\xc3\xa9"));
    assert_int_eq(6, snprintf(buf, sizeof(buf), "[%4lc]", 0xe9));
    assert_int_eq(0, strcmp(buf, "[  \xc3\xa9]"));
    errno = 0;
    assert_int_eq(-1, snprintf(buf, sizeof(buf), "%lc", 0xd800));
    assert_int_eq(EILSEQ, errno);


    // scanf() %lc, %ls and %l[ read UTF-8. The field width counts characters
    wchar_t wc;
    assert_int_eq(1, sscanf("\xe2\x82\xac", "%lc", &wc));
    assert_uint_eq(0x20ac, wc);
    assert_int_eq(1, sscanf("  a\xc3\xa9\xe2\x82\xac x", "%ls", w));
    assert_int_eq(0, wcscmp(w, gAEE));
    assert_int_eq(2, sscanf("a\xc3\xa9\xe2\x82\xac", "%2ls%lc", w, &wc));
    assert_size_eq(2, wcslen(w));
    assert_uint_eq(0x20ac, wc);
    assert_int_eq(1, sscanf("a\xc3\xa9\xe2\x82\xac\n", "%l[^\n]", w));
    assert_int_eq(0, wcscmp(w, gAEE));
    assert_int_eq(0, sscanf("\xff", "%ls", w));
    #endif
}
