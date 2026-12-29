// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_movetox(ft_ctx_t _Nonnull self, int x)
{
    if (self->type == _FT_TERM_NONE) {
        return;
    }
    if (x <= 0) {
        errno = EINVAL;
        return;
    }

    putc('\r', self->out);
    ft_ctx_move(self, x - 1, 0);
}
