//
//  perror.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <errno.h>
#include <string.h>


// C99 7.19.10.4: writes "str: message\n" to stderr. The prefix is left out if
// 'str' is NULL or empty.
void perror(const char * _Nullable str)
{
    const char* es = strerror(errno);
    const size_t slen = (str) ? strlen(str) : 0;
    bool ok = false;

    __flock(stderr);
    __fensure_writeable(stderr);
    __fensure_byte_oriented(stderr);
    __fensure_direction(stderr, __kStreamDirection_Out);

    if (slen > 0) {
        if (__fwrite_all(stderr, str, slen) != 0 || __fwrite_all(stderr, ": ", 2) != 0) {
            goto done;
        }
    }

    if (__fwrite_all(stderr, es, strlen(es)) == 0 && __fputc('\n', stderr) == 1) {
        ok = true;
    }

done:
    if (!ok) {
        stderr->flags.hasError = 1;
    }

catch:
    __funlock(stderr);
}
