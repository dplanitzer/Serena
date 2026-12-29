// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_cls(ft_ctx_t _Nonnull self)
{
    const char* str;

    switch (self->type) {
        case _FT_TERM_NONE:
            str = "\n\n";
            break;

        case _FT_TERM_VT05:
            str = "\035\037";
            break;

        case _FT_TERM_VT52:
            str = "\033H\033J";
            break;

        default:
            str = "\033[2J\033[H";
            break;
    }

    fputs(str, self->out);
}
