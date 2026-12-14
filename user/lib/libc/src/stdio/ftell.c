//
//  ftell.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <limits.h>


long ftell(FILE * _Nonnull s)
{
    long r = (long)EOF;

    __flock(s);
    __fensure_seekable(s);

    // A failure to determine the position doesn't set the error indicator
    const off_t lp = __fgetlogicalpos(s);
    if (lp >= 0ll) {
#if __LONG_WIDTH == 64
        r = (long)lp;
#else
        if (lp <= (off_t)LONG_MAX) {
            r = (long)lp;
        }
        else {
            errno = EOVERFLOW;
        }
#endif
    }

catch:
    __funlock(s);
    return r;
}
