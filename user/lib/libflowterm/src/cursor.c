// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_cursor(ft_ctx_t _Nonnull self, int op)
{
    if (!__ft_hascap(self, FT_CAP_CURSOR)) {
        return;
    }

    if (self->type == _FT_TERM_VT52) {
        fputs((op == FT_ON) ? "\033e" : "\033f", self->out);
    }
    else {
        fputs((op == FT_ON) ? "\033[?25h" : "\033[?25l", self->out);
    }
}
