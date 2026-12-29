// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_save(ft_ctx_t _Nonnull self)
{
    if (__ft_hascap(self, FT_CAP_SAVE)) {
        fputs((self->type == _FT_TERM_VT52) ? "\033j" : "\0337", self->out);
    }
}

void ft_ctx_restore(ft_ctx_t _Nonnull self)
{
    if (__ft_hascap(self, FT_CAP_SAVE)) {
        fputs((self->type == _FT_TERM_VT52) ? "\033k" : "\0338", self->out);
    }
}
