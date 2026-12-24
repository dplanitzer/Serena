// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_insertmode(int op)
{
    if (__ft_hascap(_FT_CAP_INSERT_MODE)) {
        fputs((op == FT_ON) ? "\033[4h" : "\033[4l", termout);
    }
}
