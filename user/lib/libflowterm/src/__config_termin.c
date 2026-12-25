// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <serena/fd.h>

#define FLAGS_MASK  FT_NONBLOCKING

static int          g_termin_mode;
static unsigned int g_termin_flags;


void __ft_config_termin(unsigned int flags)
{    
    if (g_termin_flags != (flags & FLAGS_MASK)) {
        if ((flags & FT_NONBLOCKING) == FT_NONBLOCKING) {
            fd_setflags(__ft_termin_fd, FD_FOP_ADD, O_NONBLOCK);
        }
        else {
            fd_setflags(__ft_termin_fd, FD_FOP_REMOVE, O_NONBLOCK);
        }

        g_termin_flags = flags & FLAGS_MASK;
    }
}

// Unconditionally switches the terminal input back to blocking mode. We can't trust
// g_termin_flags here because O_NONBLOCK is shared with all processes that use the
// same terminal input. E.g. a child process may have turned it on.
void __ft_reset_termin(void)
{
    if (__ft_termin_fd >= 0) {
        fd_setflags(__ft_termin_fd, FD_FOP_REMOVE, O_NONBLOCK);
    }

    g_termin_flags = 0;
}
