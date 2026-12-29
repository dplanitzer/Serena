// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_autowrap(ft_ctx_t _Nonnull self, int op)
{
    if (!__ft_hascap(self, FT_CAP_AUTOWRAP)) {
        return;
    }

    if (self->type == _FT_TERM_VT52) {
        fputs((op == FT_ON) ? "\033v" : "\033w", self->out);
    }
    else {
        fputs((op == FT_ON) ? "\033[?7h" : "\033[?7l", self->out);
    }
}
