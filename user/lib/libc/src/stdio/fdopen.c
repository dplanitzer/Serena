//
//  fdopen.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <stdlib.h>
#include <serena/fd.h>

FILE * _Nullable fdopen(int fd, const char * _Nonnull mode)
{
    const int ftype = fd_type(fd);
    __FILE_Mode sm;

    if (ftype > FD_TYPE_INVALID && !__fopen_parse_mode(mode, &sm)) {
        __FD_FILE* self;

        if ((self = malloc(SIZE_OF_FILE_SUBCLASS(__FD_FILE))) == NULL) {
            return NULL;
        }

        if (__fdopen_init(self, fd, sm | __kStreamMode_FreeOnClose) == 0) {
            int bufmod;
            size_t bufsiz;

            if (ftype == FD_TYPE_TERMINAL) {
                bufmod = _IOLBF;
                bufsiz = 256;
            }
            else {
                bufmod = _IOFBF;
                bufsiz = BUFSIZ;
            }

            // Ignore a memory alloc failure - just return an unbuffered stream.
            // Restore errno because fdopen() succeeds (C99 7.5: no library
            // function sets errno to 0)
            const int saved_errno = errno;
            if (__setvbuf((FILE*)self, NULL, bufmod, bufsiz) == EOF) {
                errno = saved_errno;
            }

            __freg_file((FILE*)self);
            return (FILE*)self;
        }

        free(self);
    }

    return NULL;
}
