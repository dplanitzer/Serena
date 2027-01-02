// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/fd.h>

int fd_preallocate(int fd, off_t size, int flags)
{
    return (int)_syscall(SC_fd_preallocate, fd, size, flags);
}
