//
//  mb_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <uchar.h>
#include <wchar.h>
#include "asserts.h"


void mb_test(int argc, char *argv[])
{
    #if 1
    printf("XXX not yet\n");
    #else
    mbstate_t st;
    wchar_t wc;
    char buf[8];


    // mbrtowc(): 1 - 4 byte characters and NUL
    memset(&st, 0, sizeof(st));
    assert_size_eq(1, mbrtowc(&wc, "A", 1, &st));
    assert_uint_eq(0x41, wc);
    assert_size_eq(2, mbrtowc(&wc, "\xc3\xa9", 2, &st));
    assert_uint_eq(0xe9, wc);
    assert_size_eq(3, mbrtowc(&wc, "\xe2\x82\xac", 3, &st));
    assert_uint_eq(0x20ac, wc);
    assert_size_eq(4, mbrtowc(&wc, "\xf0\x9f\x98\x80", 4, &st));
    assert_uint_eq(0x1f600, wc);
    assert_size_eq(0, mbrtowc(&wc, "", 1, &st));
    assert_uint_eq(0, wc);
    assert_size_eq((size_t)-2, mbrtowc(&wc, "A", 0, &st));


    // A character split across calls
    assert_size_eq((size_t)-2, mbrtowc(&wc, "\xe2", 1, &st));
    assert_false(mbsinit(&st));
    assert_size_eq((size_t)-2, mbrtowc(&wc, "\x82", 1, &st));
    assert_size_eq(1, mbrtowc(&wc, "\xac", 1, &st));
    assert_uint_eq(0x20ac, wc);
    assert_true(mbsinit(&st));
    assert_true(mbsinit(NULL));
    assert_size_eq((size_t)-2, mbrlen("\xe2\x82", 2, NULL));


    // Invalid: continuation byte, overlong, surrogate, > U+10FFFF. Detected at
    // the second byte already
    errno = 0;
    assert_size_eq((size_t)-1, mbrtowc(&wc, "\x80", 1, &st));
    assert_int_eq(EILSEQ, errno);
    assert_size_eq((size_t)-1, mbrtowc(&wc, "\xc0\x80", 2, &st));
    assert_size_eq((size_t)-1, mbrtowc(&wc, "\xe0\x80", 2, &st));
    assert_size_eq((size_t)-1, mbrtowc(&wc, "\xed\xa0\x80", 3, &st));
    assert_size_eq((size_t)-1, mbrtowc(&wc, "\xf4\x90\x80\x80", 4, &st));
    assert_true(mbsinit(&st));


    // wcrtomb()
    assert_size_eq(3, wcrtomb(buf, 0x20ac, &st));
    assert_int_eq(0, memcmp(buf, "\xe2\x82\xac", 3));
    assert_size_eq(1, wcrtomb(buf, 0, &st));
    assert_int_eq(0, buf[0]);
    assert_size_eq((size_t)-1, wcrtomb(buf, 0xd800, &st));
    assert_size_eq((size_t)-1, wcrtomb(buf, 0x110000, &st));


    // mbsrtowcs()
    const char* s = "a\xc3\xa9\xe2\x82\xac";
    wchar_t wbuf[8];
    assert_size_eq(3, mbsrtowcs(NULL, &s, 0, NULL));
    assert_size_eq(2, mbsrtowcs(wbuf, &s, 2, &st));
    assert_uint_eq(0xe9, wbuf[1]);
    assert_int_eq(0, strcmp(s, "\xe2\x82\xac"));
    assert_size_eq(1, mbsrtowcs(wbuf, &s, 8, &st));
    assert_uint_eq(0x20ac, wbuf[0]);
    assert_uint_eq(0, wbuf[1]);
    assert_null(s);
    s = "a\xff";
    assert_size_eq((size_t)-1, mbsrtowcs(wbuf, &s, 8, &st));
    assert_int_eq(0, strcmp(s, "\xff"));


    // wcsrtombs(): the euro sign doesn't fit into the remaining 2 bytes
    static const wchar_t wstr[] = {0x61, 0xe9, 0x20ac, 0};
    const wchar_t* ws = wstr;
    char mbuf[8];
    assert_size_eq(6, wcsrtombs(NULL, &ws, 0, NULL));
    assert_size_eq(3, wcsrtombs(mbuf, &ws, 5, &st));
    assert_int_eq(0, memcmp(mbuf, "a\xc3\xa9", 3));
    assert_ptr_eq(&wstr[2], ws);
    assert_size_eq(3, wcsrtombs(mbuf, &ws, 8, &st));
    assert_int_eq(0, strcmp(mbuf, "\xe2\x82\xac"));
    assert_null(ws);


    // btowc(), wctob()
    assert_int_eq('A', btowc('A'));
    assert_int_eq(WEOF, btowc(0xc3));
    assert_int_eq(WEOF, btowc(EOF));
    assert_int_eq('z', wctob('z'));
    assert_int_eq(EOF, wctob(0xe9));


    // mblen(), mbtowc(), wctomb(): incomplete characters are an error. UTF-8 is
    // not state-dependent
    assert_int_eq(0, mblen(NULL, 0));
    assert_int_eq(0, mbtowc(NULL, NULL, 0));
    assert_int_eq(0, wctomb(NULL, 0));
    assert_int_eq(3, mblen("\xe2\x82\xac", 3));
    assert_int_eq(-1, mblen("\xe2\x82", 2));
    assert_int_eq(0, mblen("", 1));
    assert_int_eq(2, mbtowc(&wc, "\xc3\xa9", 4));
    assert_uint_eq(0xe9, wc);
    assert_int_eq(-1, mbtowc(&wc, "\xff", 1));
    assert_int_eq(4, wctomb(buf, 0x1f600));
    assert_int_eq(0, memcmp(buf, "\xf0\x9f\x98\x80", 4));
    assert_int_eq(-1, wctomb(buf, 0xdfff));


    // mbstowcs(), wcstombs()
    assert_size_eq(3, mbstowcs(NULL, "a\xc3\xa9\xe2\x82\xac", 0));
    assert_size_eq(3, mbstowcs(wbuf, "a\xc3\xa9\xe2\x82\xac", 8));
    assert_uint_eq(0x20ac, wbuf[2]);
    assert_uint_eq(0, wbuf[3]);
    assert_size_eq((size_t)-1, mbstowcs(wbuf, "\xc3", 8));
    assert_size_eq(6, wcstombs(NULL, wstr, 0));
    assert_size_eq(6, wcstombs(mbuf, wstr, sizeof(mbuf)));
    assert_int_eq(0, strcmp(mbuf, "a\xc3\xa9\xe2\x82\xac"));


    // uchar.h: mbrtoc16() and c16rtomb() with a surrogate pair for U+1F600
    char16_t c16;
    memset(&st, 0, sizeof(st));
    assert_size_eq(4, mbrtoc16(&c16, "\xf0\x9f\x98\x80", 4, &st));
    assert_uint_eq(0xd83d, c16);
    assert_false(mbsinit(&st));
    assert_size_eq((size_t)-3, mbrtoc16(&c16, "", 0, &st));
    assert_uint_eq(0xde00, c16);
    assert_true(mbsinit(&st));
    assert_size_eq(2, mbrtoc16(&c16, "\xc3\xa9", 2, &st));
    assert_uint_eq(0xe9, c16);

    assert_size_eq(0, c16rtomb(buf, 0xd83d, &st));
    assert_size_eq(4, c16rtomb(buf, 0xde00, &st));
    assert_int_eq(0, memcmp(buf, "\xf0\x9f\x98\x80", 4));
    assert_size_eq(3, c16rtomb(buf, 0x20ac, &st));
    assert_size_eq((size_t)-1, c16rtomb(buf, 0xde00, &st));     // unpaired low surrogate


    // mbrtoc8() and c8rtomb(): UTF-8 code units one at a time
    char8_t c8;
    memset(&st, 0, sizeof(st));
    assert_size_eq(3, mbrtoc8(&c8, "\xe2\x82\xac", 3, &st));
    assert_uint_eq(0xe2, c8);
    assert_size_eq((size_t)-3, mbrtoc8(&c8, "", 0, &st));
    assert_uint_eq(0x82, c8);
    assert_size_eq((size_t)-3, mbrtoc8(&c8, "", 0, &st));
    assert_uint_eq(0xac, c8);
    assert_true(mbsinit(&st));
    assert_size_eq((size_t)-1, mbrtoc8(&c8, "\xc0\x80", 2, &st));

    assert_size_eq(0, c8rtomb(buf, 0xe2, &st));
    assert_size_eq(0, c8rtomb(buf, 0x82, &st));
    assert_size_eq(3, c8rtomb(buf, 0xac, &st));
    assert_int_eq(0, memcmp(buf, "\xe2\x82\xac", 3));


    // mbrtoc32(), c32rtomb()
    char32_t c32;
    assert_size_eq(4, mbrtoc32(&c32, "\xf0\x9f\x98\x80", 4, &st));
    assert_uint_eq(0x1f600, c32);
    assert_size_eq(2, c32rtomb(buf, 0xe9, &st));
    #endif
}
