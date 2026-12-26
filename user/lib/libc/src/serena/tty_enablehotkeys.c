// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


int tty_enablehotkeys(int fd, int flag)
{
    return fd_cntl(fd, IOCMD_TTY_ENABLE_HOTKEYS, flag);
}
