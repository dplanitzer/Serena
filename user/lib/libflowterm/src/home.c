// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_home(void)
{
    switch (__ft_term_type) {
        case _FT_TERM_NONE:
            break;

        case _FT_TERM_VT05:
            putc('\035', termout);
            break;

        case _FT_TERM_VT52:
            fputs("\033H", termout);
            break;

        default:
            fputs("\033[H", termout);
            break;
    }
}
