// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/_syscall.h>

fd_flags_t fd_flags(int fd)
{
    fd_flags_t flags;

    if (_syscall(SC_fd_setflags, fd, _FD_FOP_NOP, 0, &flags) == 0) {
        return flags;
    }
    else {
        return -1;
    }
}
