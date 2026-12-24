// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_autowrap(int op)
{
    if (!__ft_hascap(_FT_CAP_AUTOWRAP)) {
        return;
    }

    if (__ft_term_type == _FT_TERM_VT52) {
        fputs((op == FT_ON) ? "\033v" : "\033w", termout);
    }
    else {
        fputs((op == FT_ON) ? "\033[?7h" : "\033[?7l", termout);
    }
}
