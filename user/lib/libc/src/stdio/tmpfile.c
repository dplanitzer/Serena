//
//  tmpfile.c
//  libc
//
//  Created by Dietmar Planitzer on 2/7/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <stdio.h>
#include <serena/file.h>
#include "__stdio.h"


FILE * _Nullable tmpfile(void)
{
    char path[L_tmpnam];
    int fd;

    if (__tmpnam_r(path, &fd) == NULL) {
        return NULL;
    }

    // Remove the name right away. The open descriptor keeps the file alive
    // until it is closed. This way no file is left behind if fdopen() fails.
    //XXX tmp - replace with kOpen_Private once the kernel supports this option
    fs_remove(NULL, path);

    FILE* fp = fdopen(fd, "wb+");
    if (fp == NULL) {
        const int saved_errno = errno;     // report the fdopen() error
        fd_close(fd);
        errno = saved_errno;
        return NULL;
    }

    return fp;
}
