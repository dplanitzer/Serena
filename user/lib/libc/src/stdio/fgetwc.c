//
//  fgetwc.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <wchar.h>
#include <ext/__utf8.h>


// Reads the bytes of the next UTF-8 character with __fgetc() and decodes them.
// Returns the pushed back wide character first.
// Expects:
// - 's' is readable, wide oriented and its direction is in
int __fgetwc(FILE * _Nonnull _Restrict s, unsigned int * _Nonnull _Restrict pwc)
{
    __utf8_state_t* st = (__utf8_state_t*)&s->mbstate;

    if (s->wugbCount > 0) {
        s->wugbCount = 0;
        *pwc = s->wugb;
        return 1;
    }

    for (;;) {
        char ch;
        uint32_t cp;
        const ssize_t r = __fgetc(&ch, s);

        if (r == 0) {
            // EOF in the middle of a character is an encoding error
            if (!__utf8_state_isinitial(st)) {
                __utf8_state_init(st);
                errno = EILSEQ;
                return __FWC_ENCERR;
            }
            return __FWC_EOF;
        }
        if (r < 0) {
            return __FWC_IOERR;
        }

        const int dr = __utf8_decode(st, &ch, 1, &cp);
        if (dr == __UTF8_INVALID) {
            errno = EILSEQ;
            return __FWC_ENCERR;
        }
        if (dr != __UTF8_INCOMPLETE) {
            *pwc = cp;
            return 1;
        }
    }
}

// C99 7.24.3.1 (C11 7.29.3.1): an encoding error sets the error indicator
wint_t fgetwc(FILE * _Nonnull s)
{
    wint_t r = WEOF;
    unsigned int wc;

    __flock(s);
    __fensure_no_eof(s);
    __fensure_readable(s);
    __fensure_wide_oriented(s);
    __fensure_direction(s, __kStreamDirection_In);

    switch (__fgetwc(s, &wc)) {
        case 1:
            r = (wint_t)wc;
            break;

        case __FWC_EOF:
            s->flags.hasEof = 1;
            break;

        default:
            // I/O or encoding error
            s->flags.hasError = 1;
            break;
    }

catch:
    __funlock(s);
    return r;
}

wint_t getwc(FILE * _Nonnull s)
{
    return fgetwc(s);
}

wint_t getwchar(void)
{
    return fgetwc(stdin);
}
