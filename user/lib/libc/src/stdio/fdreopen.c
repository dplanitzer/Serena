//
//  fdreopen.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"


FILE * _Nullable fdreopen(int fd, const char * _Nonnull _Restrict mode, FILE * _Nonnull _Restrict s)
{
    __FILE_Mode sm;
    int r = EOF;

    if (!__fopen_parse_mode(mode, &sm)) {
        __flock(s);
        __fclose(s);

        r = __fdopen_init((__FD_FILE*)s, fd, sm | __kStreamMode_Reinit);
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
