//
//  puts.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <limits.h>
#include <string.h>


int puts(const char * _Nonnull str)
{
    int r = EOF;

    __flock(stdout);
    __fensure_writeable(stdout);
    __fensure_byte_oriented(stdout);
    __fensure_direction(stdout, __kStreamDirection_Out);

    // Success only if the whole string and the newline were written. The return
    // value is the (nonnegative) number of characters, clamped to INT_MAX.
    const size_t len = strlen(str);

    if (__fwrite_all(stdout, str, len) == 0 && __fputc('\n', stdout) == 1) {
        r = (int)__min(len, (size_t)(INT_MAX - 1)) + 1;
    }
    else {
        stdout->flags.hasError = 1;
    }

catch:
    __funlock(stdout);
    return r;
}
