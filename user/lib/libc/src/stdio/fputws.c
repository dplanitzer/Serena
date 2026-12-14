//
//  fputws.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <wchar.h>
#include <ext/__utf8.h>


// C99 7.24.3.4: returns EOF on a write or encoding error and a nonnegative
// value otherwise
int fputws(const wchar_t * _Nonnull _Restrict ws, FILE * _Nonnull _Restrict s)
{
    int r = EOF;

    __flock(s);
    __fensure_writeable(s);
    __fensure_wide_oriented(s);
    __fensure_direction(s, __kStreamDirection_Out);

    while (*ws != 0) {
        if (__fputwc((unsigned int)*ws++, s) != 1) {
            s->flags.hasError = 1;
            goto catch;
        }
    }
    r = 0;

catch:
    __funlock(s);
    return r;
}
