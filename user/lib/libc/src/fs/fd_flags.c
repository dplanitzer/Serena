// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/_syscall.h>

fd_flags_t fd_flags(int fd)
{
    return (fd_flags_t)_syscall3(SC_fd_setflags, fd, _FD_FOP_NOP, 0);
}
