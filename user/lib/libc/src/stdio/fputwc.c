//
//  fputwc.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <wchar.h>
#include <ext/__utf8.h>


// Encodes 'wc' as UTF-8 and writes the bytes.
// Expects:
// - 's' is writeable, wide oriented and its direction is out
int __fputwc(unsigned int wc, FILE * _Nonnull s)
{
    char buf[__UTF8_MAX];
    const int n = __utf8_encode(wc, buf);

    if (n < 0) {
        errno = EILSEQ;
        return __FWC_ENCERR;
    }
    return (__fwrite_all(s, buf, (size_t)n) == 0) ? 1 : __FWC_IOERR;
}

// C99 7.24.3.3: an encoding error or a write error sets the error indicator
wint_t fputwc(wchar_t c, FILE * _Nonnull s)
{
    wint_t r = WEOF;

    __flock(s);
    __fensure_writeable(s);
    __fensure_wide_oriented(s);
    __fensure_direction(s, __kStreamDirection_Out);

    if (__fputwc((unsigned int)c, s) == 1) {
        r = (wint_t)c;
    }
    else {
        s->flags.hasError = 1;
    }

catch:
    __funlock(s);
    return r;
}

wint_t putwc(wchar_t c, FILE * _Nonnull s)
{
    return fputwc(c, s);
}

wint_t putwchar(wchar_t c)
{
    return fputwc(c, stdout);
}
