// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/_syscall.h>

int fd_type(int fd)
{
    // This is FD_TYPE_INVALID (-1) on an error
    return (int)_syscall1(SC_fd_type, fd);
}
