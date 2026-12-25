// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "__stdio.h"


// Expects:
// - 's' is not NULL
// - 's' direction is out
// - 's' is writeable
// - 's' is byte-oriented
// Returns the number of bytes written on success; < 0 on error
ssize_t __fputc(char ch, FILE * _Nonnull s)
{
    char bufMode = s->flags.bufferMode;


    if (bufMode == _IONBF) {
        return s->cb.write(s->context, &ch, 1);
    }

    if (ch == '\n' && bufMode == _IOLBF) {
        // Put the newline into the buffer so that we can flush the line
        // together with its terminating \n in one go. That way a line-based
        // reader can pick up the whole line quicker. Make room first if the
        // buffer is full. The line is always transmitted including the \n
        // (C99 7.19.3p3).
        if (s->bufferCount == s->bufferCapacity && __fflush(s) == EOF) {
            return -1;
        }

        s->buffer[s->bufferCount++] = '\n';
        return (__fflush(s) == EOF) ? -1 : 1;
    }
    else if (s->bufferCount == s->bufferCapacity) {
        if (__fflush(s) == EOF) {
            return -1;
        }
    }

    s->buffer[s->bufferCount++] = ch;
    return 1;
}

int fputc(int ch, FILE * _Nonnull s)
{
    const char ch8 = (const unsigned char)ch;
    int r = EOF;

    __flock(s);

    // Fast path: the last operation was a byte oriented write too, which means that the
    // stream is writeable, and the character just goes into the buffer. An unbuffered
    // stream has a buffer capacity of 0.
    if (s->flags.direction == __kStreamDirection_Out
        && s->flags.orientation == __kStreamOrientation_Byte
        && s->bufferCount < s->bufferCapacity
        && (ch8 != '\n' || s->flags.bufferMode == _IOFBF)) {
        s->buffer[s->bufferCount++] = ch8;
        r = (int)(unsigned char)ch8;
        goto catch;
    }

    __fensure_writeable(s);
    __fensure_byte_oriented(s);
    __fensure_direction(s, __kStreamDirection_Out);

    const ssize_t nBytesWritten = __fputc(ch8, s);

    if (nBytesWritten == 1) {
        // C99 7.19.7.3: the character written as an unsigned char converted to an int
        r = (int)(unsigned char)ch8;
    }
    else {
        s->flags.hasError = 1;
    }

catch:
    __funlock(s);
    return r;
}
