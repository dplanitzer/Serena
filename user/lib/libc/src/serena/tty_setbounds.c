// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


int tty_setbounds(int fd, const tty_bounds_t* _Nonnull bounds)
{
    return fd_cntl(fd, IOCMD_TTY_SET_BOUNDS, bounds);
}
