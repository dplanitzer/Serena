// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


ssize_t tty_read_output(int fd, const nanotime_t* _Nonnull deadline, void* _Nonnull buf, size_t nbytes)
{
    return (ssize_t)fd_cntl(fd, IOCMD_TTY_READ_OUTPUT, deadline, buf, nbytes);
}
