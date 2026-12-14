//
//  setvbuf.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <stdlib.h>
#include <ext/limits.h>


int __setvbuf(FILE * _Nonnull _Restrict s, char * _Nullable _Restrict buffer, int mode, size_t size)
{
    switch (mode) {
        case _IOFBF:
        case _IOLBF:
        case _IONBF:
            break;

        default:
            errno = EINVAL;
            return EOF;
    }

    if (size > SSIZE_MAX || (mode > _IONBF && size < 1)) {
        errno = EINVAL;
        return EOF;
    }


    // C99 7.19.5.6 only allows setvbuf() before any other operation on the
    // stream. Don't lose buffered data if it is called later anyway: write out
    // unwritten data and refuse to replace a buffer that holds unread data.
    if (s->flags.direction == __kStreamDirection_Out) {
        if (__fflush(s) == EOF) {
            return EOF;
        }
    }
    else if (s->flags.direction == __kStreamDirection_In && s->bufferIndex < s->bufferCount) {
        errno = EINVAL;
        return EOF;
    }

    
    if (s->flags.bufferOwned) {
        free(s->buffer);
    }
    s->buffer = NULL;
    s->bufferCapacity = 0;
    s->bufferCount = 0;
    s->bufferIndex = 0;     // empty buffer: bufferIndex == bufferCount
    s->flags.bufferOwned = 0;
    s->flags.bufferMode = _IONBF;


    if (mode == _IOLBF || mode == _IOFBF) {
        if (buffer == NULL) {
            buffer = malloc(size);
            if (buffer == NULL) {
                return EOF;
            }

            s->flags.bufferOwned = 1;
        }
        else {
            s->flags.bufferOwned = 0;
        }
        s->buffer = buffer;
        s->bufferCapacity = size;
        s->flags.bufferMode = mode;
    }

    return 0;
}

int setvbuf(FILE * _Nonnull _Restrict s, char * _Nullable _Restrict buffer, int mode, size_t size)
{
    int r;

    __flock(s);
    // Write out unwritten data first. A failure to do so is an I/O error and
    // sets the error indicator. __setvbuf() only reports it.
    if (s->flags.direction == __kStreamDirection_Out && __fflush(s) == EOF) {
        s->flags.hasError = 1;
        r = EOF;
    }
    else {
        r = __setvbuf(s, buffer, mode, size);
    }
    __funlock(s);

    return r;
}
