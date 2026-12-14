//
//  fread.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <string.h>
#include <ext/limits.h>
#include <ext/math.h>


// Expects:
// - 's' is not NULL
// - 's' direction is in
// - 's' is readable
// - 's' is byte-oriented
static ssize_t __fread(FILE* _Nonnull _Restrict s, void * _Nonnull _Restrict buffer, ssize_t nbytes)
{
    char* dst = buffer;
    ssize_t r, nread = 0;

    if (nbytes == 0) {
        return 0;
    }

    // A pushed back character comes first
    if (s->ugbCount > 0) {
        __fget_ugb(&dst[0], s);
        dst++;
        nbytes--;
        nread++;
        if (nbytes == 0) {
            return nread;
        }
    }

    if (s->flags.bufferMode == _IONBF) {
        r = s->cb.read(s->context, dst, nbytes);
        return (r <= 0) ? ((nread > 0) ? nread : r) : nread + r;
    }

    // _IOLBF or _IOFBF
    // Read what we can from the buffer
    if (s->bufferIndex < s->bufferCount) {
        const ssize_t bufSize = s->bufferCount - s->bufferIndex;
        const ssize_t nprefix = __min(bufSize, nbytes);

        memcpy(dst, &s->buffer[s->bufferIndex], nprefix);
        s->bufferIndex += nprefix;
        nread += nprefix;
        nbytes -= nprefix;
        dst += nprefix;
    }
    
    if (nbytes == 0) {
        return nread;
    }


    // We read the remainder directly from the file if the remainder is bigger
    // than our buffer capacity; otherwise we re-fill our buffer and read the
    // remainder from the buffer
    if (nbytes >= s->bufferCapacity) {
        r = s->cb.read(s->context, dst, nbytes);
        if (r <= 0) {
            return (nread > 0) ? nread : r;
        }
        else {
            return nread + r;
        }
    }
    else {
        // Buffer is empty at this point. Re-fill it
        r = __ffill(s);
        if (r <= 0) {
            return (nread > 0) ? nread : r;
        }

        nbytes = __min(nbytes, r);
        memcpy(dst, s->buffer, nbytes);
        s->bufferIndex += nbytes;

        return nread + nbytes;
    }
}

size_t fread(void * _Nonnull _Restrict buffer, size_t size, size_t count, FILE * _Nonnull _Restrict s)
{
    size_t r = 0;

    __flock(s);
    __fensure_no_eof(s);
    __fensure_readable(s);
    __fensure_byte_oriented(s);
    __fensure_direction(s, __kStreamDirection_In);

    if (size == 0 || count == 0) {
        goto catch;
    }


    char* dst = buffer;
    uint64_t nBytesToRead = (size > 1) ? (uint64_t)size * count : (uint64_t)count;
    uint64_t nBytesRead = 0;
    ssize_t res;

    while (nBytesToRead > 0) {
        res = __fread(s, dst, (ssize_t)__min(nBytesToRead, (uint64_t)SSIZE_MAX));
        if (res <= 0) {
            break;
        }

        nBytesToRead -= (uint64_t)res;
        nBytesRead += (uint64_t)res;
        dst += res;
    }


    r = (size > 1) ? nBytesRead / size : nBytesRead;

    // C99 7.19.8.1: the caller tells end-of-file and a read error apart with
    // feof()/ferror(). So set the indicator even if some bytes were read.
    if (nBytesToRead > 0) {
        if (res == 0) {
            s->flags.hasEof = 1;
        }
        else {
            s->flags.hasError = 1;
        }
    }

catch:
    __funlock(s);
    return r;
}
