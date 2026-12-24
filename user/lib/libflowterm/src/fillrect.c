// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_fillrect(unsigned int ch, int width, int height)
{
    if (__ft_term_type == _FT_TERM_NONE || width <= 0 || height <= 0) {
        return;
    }

    for (int y = 0; y < height - 1; y++) {
        ft_hline(ch, width);
        ft_move(-width, 1);
    }

    ft_hline(ch, width);
}

void ft_clearrect(int width, int height)
{
    ft_fillrect(' ', width, height);
}
