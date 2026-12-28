// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


int tty_hotkeysenabled(int fd)
{
    return fd_cntl(fd, IOCMD_TTY_HOTKEYS_ENABLED);
}
