// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


int tty_discard(int fd, int mask)
{
    return fd_cntl(fd, IOCMD_TTY_DISCARD, mask);
}
