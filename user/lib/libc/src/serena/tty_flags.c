// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


tty_flags_t tty_flags(int fd)
{
    return fd_cntl(fd, IOCMD_TTY_SETFLAGS, _FD_FOP_NOP, 0);
}
