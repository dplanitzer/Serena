//
//  fileno.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"


int fileno(FILE * _Nonnull s)
{
    int r = EOF;

    __flock(s);
    if (s->cb.read == (FILE_Read)__fd_read) {
        r = ((__FD_FILE*)s)->v.fd;
    }
    else {
        // The stream isn't associated with a file descriptor (POSIX)
        errno = EBADF;
    }
    __funlock(s);

    return r;
}
