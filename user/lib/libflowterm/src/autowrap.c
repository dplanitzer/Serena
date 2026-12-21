// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_autowrap(int op)
{
    if (__ft_termout_do_esc) {
        fputs((op == FT_ON) ? "\033[?7h" : "\033[?7l", termout);
    }
}
