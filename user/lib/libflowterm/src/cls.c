// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_cls(void)
{
    const char* str;

    if (__ft_termout_do_esc) {
        str = "\033[2J\033[H";
    }
    else {
        str = "\n\n";
    }

    fputs(str, termout);
}
