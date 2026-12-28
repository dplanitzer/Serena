// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


pid_t tty_foreground(int fd)
{
    return (pid_t)fd_cntl(fd, IOCMD_TTY_FOREGROUND);
}
