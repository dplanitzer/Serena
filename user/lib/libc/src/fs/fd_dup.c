// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/fd.h>


int fd_dup(int fd, int min_fd)
{
    return (int)_syscall2(SC_fd_dup, fd, min_fd);
}
