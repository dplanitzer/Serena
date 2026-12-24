// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


int tty_setforeground(int fd, pid_t pgrp)
{
    return fd_cntl(fd, IOCMD_TTY_SET_FOREGROUND, pgrp);
}
