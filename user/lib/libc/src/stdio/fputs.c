//
//  fputs.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <limits.h>
#include <string.h>


int fputs(const char * _Nonnull _Restrict str, FILE * _Nonnull _Restrict s)
{
    int r = EOF;

    __flock(s);
    __fensure_writeable(s);
    __fensure_byte_oriented(s);
    __fensure_direction(s, __kStreamDirection_Out);

    // Success only if the whole string was written. The return value is the
    // (nonnegative) number of characters, clamped to INT_MAX.
    const size_t len = strlen(str);

    if (__fwrite_all(s, str, len) == 0) {
        r = (int)__min(len, (size_t)INT_MAX);
    }
    else {
        s->flags.hasError = 1;
    }

catch:
    __funlock(s);
    return r;
}
