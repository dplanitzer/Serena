//
//  freopen.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <serena/file.h>


FILE * _Nullable freopen(const char * _Nullable _Restrict filename, const char * _Nonnull _Restrict mode, FILE * _Nonnull _Restrict s)
{
    __FILE_Mode sm;
    int r = EOF;

    // C99 7.19.5.4: a NULL filename asks to change the mode of the stream. Which
    // mode changes are permitted is implementation-defined. We don't support any
    // and leave the stream unchanged.
    if (filename == NULL) {
        errno = ENOTSUP;
        return NULL;
    }

    if (!__fopen_parse_mode(mode, &sm)) {
        __flock(s);
        __fclose(s);

        r = __fopen_filename_init((__FD_FILE*)s, filename, sm | __kStreamMode_Reinit);
        if (r == 0) {
            // Buffer the stream like fopen() does: fully buffered unless it
            // refers to a terminal or console (C99 7.19.3p7). Ignore a memory
            // alloc failure - the stream is unbuffered then.
            const int saved_errno = errno;
            const bool is_terminal = (fd_type(((__FD_FILE*)s)->v.fd) == FD_TYPE_TERMINAL);
            const int bufmod = (is_terminal) ? _IONBF : _IOFBF;
            const size_t bufsiz = (is_terminal) ? 0 : BUFSIZ;

            if (__setvbuf(s, NULL, bufmod, bufsiz) == EOF) {
                errno = saved_errno;
            }
        }
        __funlock(s);
    }
    
    if (r == 0) {
        // Register the stream again in case it was closed with fclose() before
        __freg_file(s);
        return s;
    }
    else {
        fclose(s);
        return NULL;
    }
}
