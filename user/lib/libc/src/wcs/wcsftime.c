//
//  wcsftime.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>


// C99 7.24.5.1: like strftime() but with wide strings. The format is converted
// to UTF-8, formatted by strftime() and the result is converted back. Returns 0
// if the result including the null wide character doesn't fit into 'maxsize'
// wide characters.
size_t wcsftime(wchar_t * _Nonnull _Restrict s, size_t maxsize, const wchar_t * _Nonnull _Restrict format, const struct tm * _Nonnull _Restrict timeptr)
{
    char fbuf[64], obuf[128];
    char* mbfmt = fbuf;
    char* mbout = obuf;
    size_t r = 0;
    mbstate_t st;
    const wchar_t* wp = format;

    if (maxsize == 0) {
        return 0;
    }


    // Format string to UTF-8
    memset(&st, 0, sizeof(st));
    const size_t flen = wcsrtombs(NULL, &wp, 0, &st);
    if (flen == (size_t)-1) {
        goto done;
    }
    if (flen >= sizeof(fbuf) && (mbfmt = malloc(flen + 1)) == NULL) {
        goto done;
    }
    wp = format;
    memset(&st, 0, sizeof(st));
    (void) wcsrtombs(mbfmt, &wp, flen + 1, &st);


    // A result with fewer than 'maxsize' characters needs at most 4 bytes per
    // character. The overflow check is done at runtime: vbcc folds a constant
    // like ((size_t)-1) / 4 as if it were signed
    size_t osize = maxsize * 4;
    if (osize / 4 != maxsize) {
        osize = (size_t)-1;
    }
    if (osize > sizeof(obuf) && (mbout = malloc(osize)) == NULL) {
        goto done;
    }

    if (strftime(mbout, osize, mbfmt, timeptr) > 0) {
        const char* op = mbout;

        memset(&st, 0, sizeof(st));
        const size_t n = mbsrtowcs(s, &op, maxsize, &st);
        if (n != (size_t)-1 && n < maxsize) {
            r = n;
        }
    }

done:
    // An empty result or one that doesn't fit: an empty string
    if (r == 0) {
        s[0] = 0;
    }
    if (mbfmt != fbuf) {
        free(mbfmt);
    }
    if (mbout != obuf) {
        free(mbout);
    }
    return r;
}
