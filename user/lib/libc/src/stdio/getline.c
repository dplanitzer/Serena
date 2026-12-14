//
//  getline.c
//  libc
//
//  Created by Dietmar Planitzer on 6/27/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <stdio.h>
#include <stdlib.h>
#include <ext/limits.h>
#include <ext/math.h>


ssize_t getline(char * _Nullable * _Nonnull _Restrict line, size_t * _Nonnull _Restrict n, FILE * _Nonnull _Restrict s)
{
    return getdelim(line, n, '\n', s);
}

// POSIX: *line is grown with realloc() as needed; *n is ignored if *line is NULL.
// The line includes the delimiter (if one was read) and is NUL terminated.
// Returns the number of characters stored (without the NUL) or -1 on end of
// file before any character was read or on an error.
ssize_t getdelim(char * _Nullable * _Nonnull _Restrict line, size_t * _Nonnull _Restrict n, int delimiter, FILE * _Nonnull _Restrict s)
{
    if (line == NULL || n == NULL) {
        errno = EINVAL;
        return -1;
    }

    ssize_t r = -1;
    char* buf = *line;
    size_t bufSize = (buf) ? *n : 0;
    size_t i = 0;
    const unsigned char delim8 = (unsigned char)delimiter;

    __flock(s);
    __fensure_no_eof_err(s);
    __fensure_readable(s);
    __fensure_byte_oriented(s);
    __fensure_direction(s, __kStreamDirection_In);

    for (;;) {
        char ch;
        const ssize_t res = __fgetc(&ch, s);

        if (res == 0) {
            // End of file. The indicator is set even if some characters were read
            s->flags.hasEof = 1;
            break;
        }
        if (res < 0) {
            s->flags.hasError = 1;
            goto error;
        }


        // Make room for the character and the terminating NUL
        if (i + 1 >= bufSize) {
            if (bufSize > SSIZE_MAX / 2) {
                errno = EOVERFLOW;
                s->flags.hasError = 1;
                goto error;
            }

            const size_t newBufSize = (bufSize > 0) ? bufSize * 2 : 160;
            char* newBuf = realloc(buf, newBufSize);

            if (newBuf == NULL) {
                errno = ENOMEM;
                s->flags.hasError = 1;
                goto error;
            }

            buf = newBuf;
            bufSize = newBufSize;
        }

        buf[i++] = ch;
        if ((unsigned char)ch == delim8) {
            break;
        }
    }

    if (i > 0) {
        buf[i] = '\0';
        r = (ssize_t)i;
    }

error:
    // Terminate what was read so far if there's room. The caller gets the
    // (possibly reallocated) buffer back in any case
    if (r < 0 && buf && i < bufSize) {
        buf[i] = '\0';
    }
    *line = buf;
    *n = bufSize;

catch:
    __funlock(s);
    return r;
}
