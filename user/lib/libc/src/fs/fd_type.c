// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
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
