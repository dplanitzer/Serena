//
//  wstdio_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <string.h>
#include <wchar.h>
#include <ext/stdio.h>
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


    // swprintf(): wide output. Field width and precision count wide characters.
    // Truncation is an error
    static const wchar_t gFmt1[] = {'%', 'd', '-', '%', '4', 'l', 's', '|', 0};    // "%d-%4ls|"
    static const wchar_t gFmt2[] = {'[', '%', '-', '3', 's', ']', 0};             // "[%-3s]"
    static const wchar_t gFmt3[] = {'%', '.', '2', 'l', 's', 0};                  // "%.2ls"
    static const wchar_t gAE[] = {'a', 0xe9, 0};
    assert_int_eq(8, swprintf(w, 16, gFmt1, 12, gAE));           // "12-  aé|"
    assert_uint_eq('1', w[0]);
    assert_uint_eq(' ', w[3]);
    assert_uint_eq(0xe9, w[6]);
    assert_uint_eq('|', w[7]);
    assert_uint_eq(0, w[8]);
    assert_int_eq(5, swprintf(w, 16, gFmt2, "\xc3\xa9"));      // "[é  ]"
    assert_int_eq(2, swprintf(w, 16, gFmt3, gLine));           // "aé"
    assert_uint_eq(0xe9, w[1]);
    assert_true(swprintf(w, 3, gFmt1, 12, gAE) < 0);
    assert_uint_eq(0, w[2]);


    // fwprintf() returns the number of wide characters
    fp = open_mem(store, sizeof(store), 0, "w");
    assert_not_null(fp);
    assert_int_eq(5, fwprintf(fp, gFmt2, "\xc3\xa9"));
    fclose(fp);
    assert_int_eq(0, memcmp(store, "[\xc3\xa9  ]", 6));


    // swscanf(), fwscanf() including a wide character pushed back by ungetwc()
    static const wchar_t gIn[] = {'4', '2', ' ', 0x20ac, 'x', 0};                 // "42 €x"
    static const wchar_t gFmt4[] = {'%', 'd', ' ', '%', 'l', 'c', 0};             // "%d %lc"
    int ival;
    wchar_t wc;
    assert_int_eq(2, swscanf(gIn, gFmt4, &ival, &wc));
    assert_int_eq(42, ival);
    assert_uint_eq(0x20ac, wc);

    memcpy(store, "7 \xe2\x82\xac", 5);
    fp = open_mem(store, sizeof(store), 5, "r");
    assert_not_null(fp);
    assert_int_eq('7', fgetwc(fp));
    assert_int_eq('7', ungetwc('7', fp));
    assert_int_eq(2, fwscanf(fp, gFmt4, &ival, &wc));
    assert_int_eq(7, ival);
    assert_uint_eq(0x20ac, wc);
    fclose(fp);


    // Wide mode: %s, %c and %[ read characters and store their UTF-8 bytes. The
    // field width and %n count characters
    static const wchar_t gIn2[] = {0xe9, 'a', 0x20ac, 'b', 0};                    // "éa€b"
    static const wchar_t gFmt5[] = {'%', '2', 's', '%', 'n', '%', 'c', 0};       // "%2s%n%c"
    char cbuf[16];
    char cbuf2[8];
    memset(cbuf2, 0, sizeof(cbuf2));
    assert_int_eq(2, swscanf(gIn2, gFmt5, cbuf, &ival, cbuf2));
    assert_int_eq(0, strcmp(cbuf, "\xc3\xa9" "a"));
    assert_int_eq(2, ival);
    assert_int_eq(0, strcmp(cbuf2, "\xe2\x82\xac"));
    #endif
}
