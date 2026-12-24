// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <ext/math.h>

// The VT05 and the VT52 encode a coordinate as a single ASCII character: ' ' is 1,
// '!' is 2, etc. '~' is the last printable character.
#define MAX_CHAR_COORD  ('~' - ' ' + 1)

void ft_moveto(int x, int y)
{
    char* p = __ft_outbuf;

    if (__ft_term_type == _FT_TERM_NONE) {
        return;
    }
    if (x <= 0 || y <= 0) {
        errno = EINVAL;
        return;
    }


    if (__ft_term_type == _FT_TERM_VT100) {
        *p++ = '\033';
        *p++ = '[';
        p = __ft_itoa(y, p);
        *p++ = ';';
        p = __ft_itoa(x, p);
        *p++ = 'f';
        *p = '\0';

        fputs(__ft_outbuf, termout);
    }
    else {
        const int cx = __min(x, MAX_CHAR_COORD);
        const int cy = __min(y, MAX_CHAR_COORD);

        if (__ft_term_type == _FT_TERM_VT05) {
            *p++ = '\016';
        }
        else {
            *p++ = '\033';
            *p++ = 'Y';
        }
        *p++ = ' ' + (cy - 1);
        *p++ = ' ' + (cx - 1);
        *p = '\0';

        fputs(__ft_outbuf, termout);
        ft_move(x - cx, y - cy);
    }
}
