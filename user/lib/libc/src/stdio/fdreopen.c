//
//  fdreopen.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <serena/file.h>


FILE * _Nullable fdreopen(int fd, const char * _Nonnull _Restrict mode, FILE * _Nonnull _Restrict s)
{
    __FILE_Mode sm;
    int r = EOF;

    if (!__fopen_parse_mode(mode, &sm)) {
        __flock(s);
        __fclose(s);

        r = __fdopen_init((__FD_FILE*)s, fd, sm | __kStreamMode_Reinit);
        if (r == 0) {
            // Buffer the stream like fdopen() does: line buffered if it refers
            // to a terminal or console and fully buffered otherwise (C99
            // 7.19.3p7). Ignore a memory alloc failure - the stream is
            // unbuffered then.
            const int saved_errno = errno;
            const bool is_terminal = (fd_type(fd) == FD_TYPE_TERMINAL);
            const int bufmod = (is_terminal) ? _IOLBF : _IOFBF;
            const size_t bufsiz = (is_terminal) ? 256 : BUFSIZ;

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
