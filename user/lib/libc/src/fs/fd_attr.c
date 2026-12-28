// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/_syscall.h>

int fd_attr(int fd, fs_attr_t* _Nonnull attr)
{
    return (int)_syscall2(SC_fd_attr, fd, attr);
}
