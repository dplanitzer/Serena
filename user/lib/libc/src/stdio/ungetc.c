//
//  ungetc.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"


// The pushed back character is kept in 'ugb' unless a buffered stream can put
// it back into its buffer. No seeking is involved, so it works with every
// stream (C99 7.19.7.11 guarantees one character of push back). The read
// functions return the 'ugb' character before anything else and the logical
// stream position is the physical position minus 'ugbCount'.

// Expects:
// - 's' direction is in
// - 's' ugbCount > 0
int __fget_ugb(char* _Nonnull _Restrict pch, FILE * _Nonnull _Restrict s)
{
    s->ugbCount = 0;
    *pch = s->ugb;
    return 1;
}

int __ungetc(int ch, FILE * _Nonnull s)
{
    if (ch == EOF) {
        return EOF;
    }

    const unsigned char ch8 = (const unsigned char)ch;

    if (s->flags.bufferMode > _IONBF && s->bufferIndex > 0 && s->ugbCount == 0) {
        s->bufferIndex--;
        s->buffer[s->bufferIndex] = ch8;
    }
    else {
        if (s->ugbCount > 0) {
            return EOF;
        }

        s->ugb = ch8;
        s->ugbCount = 1;
    }
    
    s->flags.hasEof = 0;
    return (int)ch8;
}

int ungetc(int ch, FILE * _Nonnull s)
{
    int r = EOF;

    __flock(s);
    __fensure_no_eof_err(s);
    __fensure_readable(s);
    __fensure_byte_oriented(s);
    __fensure_direction(s, __kStreamDirection_In);
    
    r = __ungetc(ch, s);

catch:
    __funlock(s);
    return r;
}
