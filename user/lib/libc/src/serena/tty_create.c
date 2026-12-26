// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/tty.h>


int tty_create(char* _Nonnull buf, size_t bufsiz, fs_perms_t perms)
{
    int fd;
    const int r = (int)_syscall(SC_tty_create, buf, bufsiz, perms, &fd);

    return (r == 0) ? fd : -1;
}
