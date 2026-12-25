// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "__stdio.h"
#include <string.h>
#include <ext/limits.h>
#include <ext/math.h>


// Expects:
// - 's' is not NULL
// - 's' direction is out
// - 's' is writeable
// - 's' is byte-oriented
// - 'nbytes' > 0
// - buffer mode is _IOFBF or _IOLBF
static ssize_t __fwrite_bf(FILE * _Nonnull _Restrict s, const void * _Restrict buffer, ssize_t nbytes)
{
    const char* src = buffer;
    ssize_t r, nwritten = 0;

    // Fill up the buffer as much as we can and then flush it
    if (s->bufferCount < s->bufferCapacity) {
        const ssize_t bufSize = s->bufferCapacity - s->bufferCount;
        const ssize_t nprefix = __min(bufSize, nbytes);

        memcpy(&s->buffer[s->bufferCount], src, nprefix);
        s->bufferCount += nprefix;
        nwritten += nprefix;
        nbytes -= nprefix;
        src += nprefix;
    }

    if (s->bufferCount == s->bufferCapacity && __fflush(s) == EOF) {
        return (nwritten > 0) ? nwritten : -1;
    }
    if (nbytes == 0) {
        return nwritten;
    }


    // We write the remainder directly to the stream if it wouldn't fit in the
    // buffer; otherwise we put the remainder into the buffer. We do a second
    // flush right away if we filled up the buffer again.
    if (nbytes > s->bufferCapacity) {
        r = s->cb.write(s->context, src, nbytes);
        if (r >= 0) {
            return nwritten + r;
        }
        else {
            return (nwritten > 0) ? nwritten : -1;
        }
    }
    else {
        memcpy(s->buffer, src, nbytes);
        s->bufferCount += nbytes;

        // We ignore flush errors here because everything has fit into the buffer
        // and a future flush gets another chance to attempt to write to disk.
        if (s->bufferCount == s->bufferCapacity) {
            (void) __fflush(s);
        }
        return nwritten + nbytes;
    }
}

// - 's' is not NULL
// - 's' direction is out
// - 's' is writeable
// - 's' is byte-oriented
// - 'nbytes' > 0
// - buffer mode is _IOLBF
static ssize_t __fwrite_lbf(FILE * _Nonnull _Restrict s, const void * _Restrict buffer, ssize_t nbytes)
{
    const char* src = buffer;
    const char* psrc = src;
    ssize_t nwritten = 0;
    ssize_t r;

    while (nbytes > 0) {
        const char ch = *src++;

        if (ch == '\n') {
            const ssize_t nChunk = src - psrc;

            r = __fwrite_bf(s, psrc, nChunk);
            if (r < 0) {
                return (nwritten > 0) ? nwritten : -1;
            }

            nwritten += r;
            if (r < nChunk) {
                // Only part of the line was written. Stop here so that the
                // caller continues right after the last byte that was written
                return nwritten;
            }
            psrc = src;

            r = __fflush(s);
            if (r == EOF) {
                return (nwritten > 0) ? nwritten : -1;
            }
        }
        nbytes--;
    }

    if (src != psrc) {
        r = __fwrite_bf(s, psrc, src - psrc);
        if (r < 0) {
            return (nwritten > 0) ? nwritten : -1;
        }
        nwritten += r;      // a short write is returned as is
    }

    return nwritten;
}

// Expects:
// - 's' is not NULL
// - 's' direction is out
// - 's' is writeable
// - 's' is byte-oriented
ssize_t __fwrite(FILE * _Nonnull _Restrict s, const void * _Restrict buffer, ssize_t nbytes)
{
    // Fast path: the data fits in the buffer and doesn't fill it up
    if (s->flags.bufferMode == _IOFBF && nbytes < s->bufferCapacity - s->bufferCount) {
        memcpy(&s->buffer[s->bufferCount], buffer, nbytes);
        s->bufferCount += nbytes;
        return nbytes;
    }

    if (nbytes == 0) {
        return 0;
    }

    switch (s->flags.bufferMode) {
        case _IONBF:
            return s->cb.write(s->context, buffer, nbytes);

        case _IOLBF:
            return __fwrite_lbf(s, buffer, nbytes);

        case _IOFBF:
            return __fwrite_bf(s, buffer, nbytes);

        default:
            errno = EINVAL;
            return -1;
    }
}

// Writes all 'nbytes' bytes. Calls __fwrite() repeatedly because it may write
// only part of the bytes. Doesn't set the error indicator.
// Expects:
// - 's' is not NULL
// - 's' direction is out
// - 's' is writeable
// - 's' is byte-oriented
// Returns 0 on success and EOF on error
int __fwrite_all(FILE * _Nonnull _Restrict s, const void * _Restrict buffer, size_t nbytes)
{
    const char* src = buffer;

    while (nbytes > 0) {
        const ssize_t r = __fwrite(s, src, (ssize_t)__min(nbytes, (size_t)SSIZE_MAX));

        if (r <= 0) {
            return EOF;
        }

        src += r;
        nbytes -= (size_t)r;
    }

    return 0;
}

size_t fwrite(const void * _Nonnull _Restrict buffer, size_t size, size_t count, FILE * _Nonnull _Restrict s)
{
    size_t r = 0;

    __flock(s);
    __fensure_writeable(s);
    __fensure_byte_oriented(s);
    __fensure_direction(s, __kStreamDirection_Out);

    if (size == 0 || count == 0) {
        goto catch;
    }


    const char* src = buffer;
    uint64_t nBytesToWrite = (size > 1) ? (uint64_t)size * count : (uint64_t)count;
    uint64_t nBytesWritten = 0;
    ssize_t res;

    while (nBytesToWrite > 0) {
        res = __fwrite(s, src, (ssize_t)__min(nBytesToWrite, (uint64_t)SSIZE_MAX));
        if (res <= 0) {
            break;
        }

        nBytesToWrite -= (uint64_t)res;
        nBytesWritten += (uint64_t)res;
        src += res;
    }

    r = (size > 1) ? nBytesWritten / size : nBytesWritten;
    if (nBytesToWrite > 0) {
        // C99 7.19.8.2: not everything could be written because of an error
        s->flags.hasError = 1;
    }

catch:
    __funlock(s);
    return r;
}
