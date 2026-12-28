// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/_syscall.h>

fd_flags_t fd_setflags(int fd, int op, fd_flags_t flags)
{
    const fd_flags_t old_flags = (fd_flags_t)_syscall3(SC_fd_setflags, fd, op, flags);

    return (old_flags >= 0) ? old_flags & O_MODMASK : -1;
}
