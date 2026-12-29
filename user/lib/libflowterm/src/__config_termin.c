// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <serena/fd.h>

#define FLAGS_MASK  FT_NONBLOCKING


void __ft_config_termin(ft_ctx_t _Nonnull self, unsigned int flags)
{    
    if (self->in_flags != (flags & FLAGS_MASK)) {
        if ((flags & FT_NONBLOCKING) == FT_NONBLOCKING) {
            fd_setflags(self->in_fd, FD_FOP_ADD, O_NONBLOCK);
        }
        else {
            fd_setflags(self->in_fd, FD_FOP_REMOVE, O_NONBLOCK);
        }

        self->in_flags = flags & FLAGS_MASK;
    }
}

// Unconditionally switches the terminal input back to blocking mode. We don't trust
// self->in_flags here because the application may have changed O_NONBLOCK itself with
// fd_setflags(). Other processes can't change it because it belongs to our descriptor.
void __ft_reset_termin(ft_ctx_t _Nonnull self)
{
    if (self->in_fd >= 0) {
        fd_setflags(self->in_fd, FD_FOP_REMOVE, O_NONBLOCK);
    }

    self->in_flags = 0;
}
