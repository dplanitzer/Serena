//
//  fflush.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"


// Iterates through all registered files and invokes 'f' on each one. Note that
// this function holds the file registration lock while invoking 'f'. 
int __iterate_open_files(__file_func_t _Nonnull f)
{
    int r = 0;
    
    __open_files_lock();
    queue_for_each(&__gOpenFiles, FILE, it,
        const int rx = f(it);

        if (r == 0) {
            r = rx;
        }
    );
    __open_files_unlock();

    return r;
}


// POSIX: for a stream that is reading from a file that is capable of seeking
// and not already at EOF, set the file offset to the logical stream position
// and discard the buffered input and pushed back characters. A stream that
// can't seek (e.g. a terminal or a pipe) is left alone.
static int __fflush_input(FILE* _Nonnull s)
{
    if (s->flags.direction != __kStreamDirection_In || s->cb.seek == NULL || s->flags.hasEof) {
        return 0;
    }

    const int saved_errno = errno;
    const off_t lp = __fgetlogicalpos(s);
    if (lp < 0) {
        // Not capable of seeking
        errno = saved_errno;
        return 0;
    }

    if (s->cb.seek(s->context, lp, SEEK_SET) < 0) {
        return EOF;
    }

    __fdiscard(s);
    __fdiscard_ugb(s);
    return 0;
}

static int __fflush_locked(FILE* _Nonnull s)
{
    __flock(s);
    int r = __fflush(s);
    if (r == EOF) {
        // C99 7.19.5.2: a write error sets the error indicator
        s->flags.hasError = 1;
    }
    else {
        r = __fflush_input(s);
    }
    __funlock(s);

    return r;
}

int fflush(FILE * _Nullable s)
{
    if (s) {
        return __fflush_locked(s);
    }
    else {
        return __iterate_open_files(__fflush_locked);
    }
}
