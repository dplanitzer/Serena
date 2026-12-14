//
//  ungetwc.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <wchar.h>
#include <ext/__utf8.h>


// C99 7.24.3.10: one wide character of push back is guaranteed. A successful
// call clears the EOF indicator
wint_t ungetwc(wint_t c, FILE * _Nonnull s)
{
    wint_t r = WEOF;

    __flock(s);
    __fensure_readable(s);
    __fensure_wide_oriented(s);
    __fensure_direction(s, __kStreamDirection_In);

    if (c != WEOF && s->wugbCount == 0) {
        s->wugb = (unsigned int)c;
        s->wugbCount = 1;
        s->flags.hasEof = 0;
        r = c;
    }

catch:
    __funlock(s);
    return r;
}
