// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


tty_flags_t tty_setflags(int fd, int op, tty_flags_t flags)
{
    return fd_cntl(fd, IOCMD_TTY_SETFLAGS, op, flags);
}
