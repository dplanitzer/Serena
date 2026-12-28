// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/fd.h>

int fd_close(int fd)
{
    return (int)_syscall1(SC_fd_close, fd);
}
