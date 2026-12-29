// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_insertmode(ft_ctx_t _Nonnull self, int op)
{
    if (__ft_hascap(self, FT_CAP_INSERT_MODE)) {
        fputs((op == FT_ON) ? "\033[4h" : "\033[4l", self->out);
    }
}
