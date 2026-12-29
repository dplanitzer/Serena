// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_home(ft_ctx_t _Nonnull self)
{
    switch (self->type) {
        case _FT_TERM_NONE:
            break;

        case _FT_TERM_VT05:
            putc('\035', self->out);
            break;

        case _FT_TERM_VT52:
            fputs("\033H", self->out);
            break;

        default:
            fputs("\033[H", self->out);
            break;
    }
}
