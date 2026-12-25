// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "__stdio.h"


// Expects:
// - 's' is not NULL
// - 's' is readable
// - 's' direction is in
// - 's' is byte-oriented
// Returns 1 on success; 0 on EOF; -1 on error
ssize_t __fgetc(char* _Nonnull _Restrict pch, FILE * _Nonnull _Restrict s)
{
    // A pushed back character comes first
    if (s->ugbCount > 0) {
        return __fget_ugb(pch, s);
    }

    if (s->flags.bufferMode == _IONBF) {
        return s->cb.read(s->context, pch, 1);
    }

    // _IOFBF or _IOLBF
    if (s->bufferIndex == s->bufferCount) {
        const ssize_t r = __ffill(s);

        if (r <= 0) {
            return r;
        }
    }

    *pch = s->buffer[s->bufferIndex++];
    return 1;
}

int fgetc(FILE * _Nonnull s)
{
    int r = EOF;

    __flock(s);

    // Fast path: the last operation was a byte oriented read too, which means that the
    // stream is readable, and the next character is in the buffer
    if (s->flags.direction == __kStreamDirection_In
        && s->flags.orientation == __kStreamOrientation_Byte
        && s->bufferIndex < s->bufferCount
        && s->ugbCount == 0
        && !s->flags.hasEof) {
        r = s->buffer[s->bufferIndex++];
        goto catch;
    }

    __fensure_no_eof(s);
    __fensure_readable(s);
    __fensure_byte_oriented(s);
    __fensure_direction(s, __kStreamDirection_In);

    char ch;
    const ssize_t nBytesRead = __fgetc(&ch, s);

    if (nBytesRead == 1) {
        // C99 7.19.7.1: the character as an unsigned char converted to an int
        r = (int)(unsigned char)ch;
    }
    else if (nBytesRead == 0) {
        s->flags.hasEof = 1;
    }
    else {
        s->flags.hasError = 1;
    }

catch:
    __funlock(s);
    return r;
}
