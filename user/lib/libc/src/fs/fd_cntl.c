// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <stdarg.h>
#include <serena/fd.h>
#include <serena/_syscall.h>


int fd_cntl(int fd, int cmd, ...)
{
    va_list ap;
    int r;

    // We don't know how many arguments the command has. So we always pass the maximum
    // number of words. See _syscall() on why it is safe to read that many
    va_start(ap, cmd);
    const intptr_t* args = (const intptr_t*)ap;
    r = (int)_syscall(SC_fd_cntl, fd, cmd, args[0], args[1], args[2], args[3], args[4]);
    va_end(ap);

    return r;
}
