// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


int tty_iscntl(int fd)
{
    // Only the controller end knows this command. It returns the terminal number
    return (fd_cntl(fd, IOCMD_TTY_NUMBER) >= 0) ? 1 : 0;
}
