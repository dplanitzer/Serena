//
//  wstdio_tests.c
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

// "aé€\n"
static const wchar_t gLine[] = {'a', 0xe9, 0x20ac, '\n', 0};

static FILE* open_mem(char* store, size_t capacity, size_t eof, const char* mode)
{
    FILE_Memory mem;

    mem.base = store;
    mem.initialCapacity = capacity;
    mem.maximumCapacity = capacity;
    mem.initialEof = eof;
    mem.options = 0;
    return fopen_memory(&mem, mode);
}


void wstdio_test(int argc, char *argv[])
{
    #if 1
    printf("XXX not yet\n");
    #else
    static char store[32];
    wchar_t w[16];
    FILE* fp;


    // fputwc(), fputws() write UTF-8
    fp = open_mem(store, sizeof(store), 0, "w");
    assert_not_null(fp);
    assert_int_eq(0, fwide(fp, 0));
    assert_int_eq(0x20ac, fputwc(0x20ac, fp));
    assert_true(fputws(gLine, fp) >= 0);
    assert_int_eq(1, fwide(fp, 0));
    errno = 0;
    assert_int_eq(WEOF, fputwc(0xd800, fp));
    assert_int_eq(EILSEQ, errno);
    assert_true(ferror(fp));
    fclose(fp);
    assert_int_eq(0, memcmp(store, "\xe2\x82\xac" "a\xc3\xa9\xe2\x82\xac\n", 10));


    // fgetwc(), ungetwc(), fgetws() read UTF-8
    fp = open_mem(store, sizeof(store), 10, "r");
    assert_not_null(fp);
    assert_int_eq(0x20ac, fgetwc(fp));
    assert_int_eq(0xe9, ungetwc(0xe9, fp));
    assert_int_eq(WEOF, ungetwc(0x41, fp));         // only one is guaranteed
    assert_int_eq(0xe9, fgetwc(fp));
    assert_int_eq('a', fgetwc(fp));
    assert_not_null(fgetws(w, 16, fp));
    assert_uint_eq(0xe9, w[0]);
    assert_uint_eq(0x20ac, w[1]);
    assert_uint_eq('\n', w[2]);
    assert_uint_eq(0, w[3]);
    assert_int_eq(WEOF, fgetwc(fp));
    assert_true(feof(fp));
    assert_false(ferror(fp));
    fclose(fp);


    // A byte function on a wide oriented stream fails and vice versa
    fp = open_mem(store, sizeof(store), 10, "r");
    assert_not_null(fp);
    assert_int_eq(1, fwide(fp, 1));
    assert_int_eq(1, fwide(fp, -1));                // can't change it anymore
    assert_int_eq(EOF, fgetc(fp));
    assert_true(ferror(fp));
    fclose(fp);

    fp = open_mem(store, sizeof(store), 10, "r");
    assert_not_null(fp);
    assert_int_eq(0xe2, fgetc(fp));
    assert_int_eq(-1, fwide(fp, 1));
    assert_int_eq(WEOF, fgetwc(fp));
    fclose(fp);


    // Invalid UTF-8 and a character cut off by EOF are encoding errors
    memcpy(store, "\xff" "a\xe2\x82", 4);
    fp = open_mem(store, sizeof(store), 4, "r");
    assert_not_null(fp);
    errno = 0;
    assert_int_eq(WEOF, fgetwc(fp));
    assert_int_eq(EILSEQ, errno);
    assert_true(ferror(fp));
    clearerr(fp);
    assert_int_eq('a', fgetwc(fp));
    assert_int_eq(WEOF, fgetwc(fp));
    assert_true(ferror(fp));
    fclose(fp);
    #endif
}
