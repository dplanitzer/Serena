//
//  fgets.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"


char * _Nullable fgets(char * _Nonnull _Restrict str, int count, FILE * _Nonnull _Restrict s)
{
    char* r = NULL;
    char* p = str;
    int nBytesToRead;
    int nBytesRead = 0;
    ssize_t res = 1;
    char ch;

    __flock(s);
    __fensure_no_eof_err(s);
    __fensure_readable(s);
    __fensure_byte_oriented(s);
    __fensure_direction(s, __kStreamDirection_In);

    if (count < 1) {
        errno = EINVAL;
        goto catch;
    }
    nBytesToRead = count - 1;   // only now: count - 1 would overflow for INT_MIN

    if (nBytesToRead > 0) {
        while (nBytesToRead-- > 0) {
            res = __fgetc(&ch, s);
            if (res <= 0) {
                break;
            }

            *p++ = ch;
            nBytesRead++;
            if (ch == '\n') {
                break;
            }
        }

        if (res < 0) {
            // C99: the array contents are indeterminate and NULL is returned
            // on a read error, even if some characters were read
            s->flags.hasError = 1;
        }
        else {
            if (res == 0) {
                s->flags.hasEof = 1;
            }
            if (nBytesRead > 0) {
                *p = '\0';
                r = str;
            }
        }
    }
    else {
        *str = '\0';
        r = str;
    }

catch:
    __funlock(s);
    return r;
}
