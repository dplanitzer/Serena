// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_home(void)
{
    if (__ft_termout_do_esc) {
        fputs("\033[H", termout);
    }
}
