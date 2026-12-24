// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


int tty_iscntl(int fd)
{
    int num;

    // Only the controller end knows this command
    return (fd_cntl(fd, IOCMD_TTY_NUMBER, &num) == 0) ? 1 : 0;
}
