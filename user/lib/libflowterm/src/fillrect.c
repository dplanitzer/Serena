// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_fillrect(ft_ctx_t _Nonnull self, unsigned int ch, int width, int height)
{
    if (self->type == _FT_TERM_NONE || width <= 0 || height <= 0) {
        return;
    }

    // Distance from the left edge to the cursor position after a line was drawn
    const int dx = (height > 1) ? width - 1 + __ft_advance(self, width) : 0;

    for (int y = 0; y < height - 1; y++) {
        ft_ctx_hline(self, ch, width);
        ft_ctx_move(self, -dx, 1);
    }

    ft_ctx_hline(self, ch, width);
}

void ft_ctx_clearrect(ft_ctx_t _Nonnull self, int width, int height)
{
    ft_ctx_fillrect(self, ' ', width, height);
}
