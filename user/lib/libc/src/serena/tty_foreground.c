// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


int tty_foreground(int fd, pid_t* _Nonnull pgrp)
{
    return fd_cntl(fd, IOCMD_TTY_FOREGROUND, pgrp);
}
