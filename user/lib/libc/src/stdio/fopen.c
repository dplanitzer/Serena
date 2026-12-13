//
//  fopen.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <stdlib.h>
#include <serena/file.h>


FILE * _Nullable fopen(const char * _Nonnull _Restrict filename, const char * _Nonnull _Restrict mode)
{
    __FILE_Mode sm;

    if (!__fopen_parse_mode(mode, &sm)) {
        __FD_FILE* self;

        if ((self = malloc(SIZE_OF_FILE_SUBCLASS(__FD_FILE))) == NULL) {
            return NULL;
        }

        if (__fopen_filename_init(self, filename, sm | __kStreamMode_FreeOnClose) == 0) {
            // A stream is fully buffered only if it doesn't refer to an
            // interactive device (C99 7.19.3p7). A stream that refers to a
            // terminal or console stays unbuffered.
            if (fd_type(self->v.fd) != FD_TYPE_TERMINAL) {
                // Ignore a memory alloc error - just return the stream
                // unbuffered. Restore errno because fopen() succeeds (C99 7.5:
                // no library function sets errno to 0)
                const int saved_errno = errno;
                if (__setvbuf((FILE*)self, NULL, _IOFBF, BUFSIZ) == EOF) {
                    errno = saved_errno;
                }
            }
            __freg_file((FILE*)self);
            return (FILE*)self;
        }

        free(self);
    }

    return NULL;
}
