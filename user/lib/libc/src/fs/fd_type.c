//
//  fd_type.c
//  libc
//
//  Created by Dietmar Planitzer on 4/11/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <serena/fd.h>
#include <serena/_syscall.h>

int fd_type(int fd)
{
    int type;

    if (_syscall(SC_fd_type, fd, &type) == 0) {
        return type;
    }
    else {
        return FD_TYPE_INVALID;
    }
}
