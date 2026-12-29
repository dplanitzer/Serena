// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_vline(ft_ctx_t _Nonnull self, unsigned int ch, int count)
{
    if (self->type == _FT_TERM_NONE || ch == '\0' || count <= 0) {
        return;
    }

    const int advance = (count > 1) ? __ft_advance(self, 1) : 0;

    // avoid triggering a v-scroll by not doing any v-cursor movement after the
    // last character has been printed
    while (count-- > 1) {
        putc(ch, self->out);
        ft_ctx_move(self, -advance, 1);
    }
    putc(ch, self->out);
}
