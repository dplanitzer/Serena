//
//  fseeko.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <ext/ckdint.h>


int __fseeko(FILE * _Nonnull s, off_t offset, int whence)
{
    switch (whence) {
        case SEEK_SET:
        case SEEK_CUR:
        case SEEK_END:
            break;

        default:
            errno = EINVAL;
            return EOF;
    }

    int r = EOF;

    __fensure_seekable(s);

    // SEEK_CUR is relative to the logical stream position. It differs from the
    // physical position by the buffered read-ahead or write data and a pushed
    // back character. Turn it into an absolute position before the buffer and
    // the pushed back character are discarded.
    if (whence == SEEK_CUR) {
        const off_t lp = __fgetlogicalpos(s);

        if (lp < 0) {
            goto catch;
        }
        // off_t is a long long. The new position must be representable
        if (ckd_llong_add(&offset, offset, lp)) {
            errno = EOVERFLOW;
            goto catch;
        }
        whence = SEEK_SET;
    }

    __fensure_direction(s, __kStreamDirection_Unknown);

    // A seek that fails (e.g. a negative position) doesn't set the error
    // indicator. C99 only requires a nonzero return value.
    const long long res = s->cb.seek((void*)s->context, (long long)offset, whence);
    if (res >= 0ll) {
        __fdiscard_ugb(s);
        s->flags.hasEof = 0;
        r = 0;
    }

catch:
    return r;
}

int fseeko(FILE * _Nonnull s, off_t offset, int whence)
{
    __flock(s);
    const int r = __fseeko(s, offset, whence);
    __funlock(s);

    return r;
}
