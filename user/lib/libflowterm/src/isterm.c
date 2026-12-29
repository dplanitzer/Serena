// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <serena/fd.h>

bool __ft_isterm(FILE* _Nullable s)
{
    const int fd = (s) ? fileno(s) : -1;

    return (fd >= 0 && fd_type(fd) == FD_TYPE_TERMINAL) ? true : false;
}

int ft_ctx_isterm(ft_ctx_t _Nonnull self)
{
    return __ft_isterm(self->out);
}
