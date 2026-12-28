// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/fd.h>


int fd_dup_to(int fd, int target_fd)
{
    return (int)_syscall2(SC_fd_dup_to, fd, target_fd);
}
