// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_cursor(int op)
{
    if (!__ft_hascap(_FT_CAP_CURSOR)) {
        return;
    }

    if (__ft_term_type == _FT_TERM_VT52) {
        fputs((op == FT_ON) ? "\033e" : "\033f", termout);
    }
    else {
        fputs((op == FT_ON) ? "\033[?25h" : "\033[?25l", termout);
    }
}
