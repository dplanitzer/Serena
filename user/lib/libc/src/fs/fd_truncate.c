// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/fd.h>

int fd_truncate(int fd, off_t length)
{
    return (int)_syscall(SC_fd_truncate, fd, length);
}
