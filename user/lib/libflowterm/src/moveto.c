// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <ext/math.h>

// The VT05 and the VT52 encode a coordinate as a single ASCII character: ' ' is 1,
// '!' is 2, etc. '~' is the last printable character.
#define MAX_CHAR_COORD  ('~' - ' ' + 1)

void ft_ctx_moveto(ft_ctx_t _Nonnull self, int x, int y)
{
    char* p = self->outbuf;

    if (self->type == _FT_TERM_NONE) {
        return;
    }
    if (x <= 0 || y <= 0) {
        errno = EINVAL;
        return;
    }


    if (self->type == _FT_TERM_VT100) {
        *p++ = '\033';
        *p++ = '[';
        p = __ft_itoa(y, p);
        *p++ = ';';
        p = __ft_itoa(x, p);
        *p++ = 'f';
        *p = '\0';

        fputs(self->outbuf, self->out);
    }
    else {
        const int cx = __min(x, MAX_CHAR_COORD);
        const int cy = __min(y, MAX_CHAR_COORD);

        if (self->type == _FT_TERM_VT05) {
            *p++ = '\016';
        }
        else {
            *p++ = '\033';
            *p++ = 'Y';
        }
        *p++ = ' ' + (cy - 1);
        *p++ = ' ' + (cx - 1);
        *p = '\0';

        fputs(self->outbuf, self->out);
        ft_ctx_move(self, x - cx, y - cy);
    }
}
