// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/fd.h>
#include <serena/tty.h>


int tty_sethotkeys(int fd, const tty_hotkey_t* _Nonnull keys, size_t nkeys)
{
    return fd_cntl(fd, IOCMD_TTY_SET_HOTKEYS, keys, nkeys);
}
