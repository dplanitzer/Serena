//
//  __fflush.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <assert.h>
#include <string.h>


// Flushes the buffered data in stream 's'.
// Expects:
// - 's' is not NULL
// - 'dir' is different from the current stream direction
int __fsetdir(FILE * _Nonnull s, int dir)
{
    int r = 0;

    switch (s->flags.direction) {
        case __kStreamDirection_Unknown:
            // nothing to do
            break;

        case __kStreamDirection_In:
            __fdiscard(s);
            __fdiscard_ugb(s);
            break;

        case __kStreamDirection_Out:
            r = __fflush(s);
            break;
    }

    s->flags.direction = dir;
    return r;
}

// Discards the buffered data in stream 's'.
// - 's' is not NULL
void __fdiscard(FILE * _Nonnull s)
{
    s->bufferIndex = 0;
    s->bufferCount = 0;
}

// Fills the buffer with data from stream 's'.
// Expects:
// - 's' is not NULL
// - 's' direction is in
// - buffer mode is _IOLBF or _IONBF (both modes are treated as _IOFBF for input purposes)
// - buffer is empty
// Returns the number of bytes read into the buffer on success; 0 on EOF; -1 on error
ssize_t __ffill(FILE * _Nonnull s)
{
    assert(s->bufferIndex == s->bufferCount);

    const ssize_t r = s->cb.read(s->context, s->buffer, s->bufferCapacity);
    s->bufferCount = __max(r, 0);
    s->bufferIndex = 0;

    return r;
}

// Flushes the buffered data in stream 's'. Writes until all buffered data is
// written because a write may be only partially successful. The data that
// couldn't be written stays in the buffer if a write fails.
// Expects:
// - 's' is not NULL
// Returns EOF on error; 0 on success or when it didn't do anything
int __fflush(FILE * _Nonnull s)
{
    if (s->flags.direction != __kStreamDirection_Out || s->bufferCount == 0) {
        return 0;
    }

    ssize_t nWritten = 0;
    while (nWritten < s->bufferCount) {
        const ssize_t r = s->cb.write(s->context, &s->buffer[nWritten], s->bufferCount - nWritten);

        if (r <= 0) {
            if (r == 0) {
                // No progress. Treat it as an error to avoid looping forever
                errno = EIO;
            }

            // Keep the data that wasn't written
            if (nWritten > 0) {
                s->bufferCount -= nWritten;
                memmove(s->buffer, &s->buffer[nWritten], s->bufferCount);
            }
            return EOF;
        }

        nWritten += r;
    }

    s->bufferCount = 0;
    return 0;
}
