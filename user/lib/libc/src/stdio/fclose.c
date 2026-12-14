//
//  fclose.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <stdlib.h>


int fclose(FILE * _Nonnull s)
{
    // First remove the stream from the global stream list. A stream that isn't
    // in the list isn't open. E.g. it was closed already. Don't touch it in this
    // case because it may have been freed.
    if (s == NULL || !__fdreg_file(s)) {
        errno = EBADF;
        return EOF;
    }


    // Now it's safe to destroy the stream
    __flock(s);
    const int r = __fclose(s);
    // Discard what __fclose() couldn't write so that __setvbuf() always frees
    // the buffer
    __fdiscard_buf(s);
    __setvbuf(s, NULL, _IONBF, 0);
    __funlock(s);

    // A stream that isn't freed (e.g. stdout) keeps its mutex. It is a null
    // stream now and further operations on it fail instead of crashing
    if (s->flags.shouldFreeOnClose) {
        mtx_destroy(&s->lock);
        free(s);
    }

    return r;
}
