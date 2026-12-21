// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_save(void)
{
    if (__ft_termout_do_esc) {
        fputs("\0337", termout);
    }
}

void ft_restore(void)
{
    if (__ft_termout_do_esc) {
        fputs("\0338", termout);
    }
}
