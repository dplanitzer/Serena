// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_movetox(int x)
{
    if (__ft_term_type == _FT_TERM_NONE) {
        return;
    }
    if (x <= 0) {
        errno = EINVAL;
        return;
    }

    putc('\r', termout);
    ft_move(x - 1, 0);
}
