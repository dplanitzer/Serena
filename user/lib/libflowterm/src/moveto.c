// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_moveto(int x, int y)
{
    if (!__ft_termout_do_esc) {
        return;
    }
    if (x <= 0 || y <= 0) {
        errno = EINVAL;
        return;
    }

    
    char* p = __ft_outbuf;

    *p++ = '\033';
    *p++ = '[';
    p = __ft_itoa(y, p);
    *p++ = ';';
    p = __ft_itoa(x, p);
    *p++ = 'f';
    *p = '\0';

    fputs(__ft_outbuf, termout);
}
