// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_save(void)
{
    if (__ft_hascap(_FT_CAP_SAVE)) {
        fputs((__ft_term_type == _FT_TERM_VT52) ? "\033j" : "\0337", termout);
    }
}

void ft_restore(void)
{
    if (__ft_hascap(_FT_CAP_SAVE)) {
        fputs((__ft_term_type == _FT_TERM_VT52) ? "\033k" : "\0338", termout);
    }
}
