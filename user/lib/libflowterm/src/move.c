// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <ext/math.h>

// Outputs the control sequence 'seq' 'count' times. The VT05 and the VT52 are only
// able to move the cursor by a single cell at a time.
static void _repeat(ft_ctx_t _Nonnull self, const char* _Nonnull seq, int count)
{
    while (count-- > 0) {
        fputs(seq, self->out);
    }
}

static char* _Nonnull _add_move(int count, char dir, char* _Nonnull p)
{
    *p++ = '\033';
    *p++ = '[';
    if (count > 1) {
        p = __ft_itoa(count, p);
    }
    *p++ = dir;

    return p;
}

void ft_ctx_move(ft_ctx_t _Nonnull self, int dx, int dy)
{
    const int cx = __abs(dx);
    const int cy = __abs(dy);

    switch (self->type) {
        case _FT_TERM_NONE:
            break;

        case _FT_TERM_VT05:
            _repeat(self, (dx < 0) ? "\010" : "\030", cx);
            _repeat(self, (dy < 0) ? "\032" : "\013", cy);
            break;

        case _FT_TERM_VT52:
            _repeat(self, (dx < 0) ? "\033D" : "\033C", cx);
            _repeat(self, (dy < 0) ? "\033A" : "\033B", cy);
            break;

        default: {
            char* p = self->outbuf;

            if (cx > 0) {
                p = _add_move(cx, (dx < 0) ? 'D' : 'C', p);
            }
            if (cy > 0) {
                p = _add_move(cy, (dy < 0) ? 'A' : 'B', p);
            }
            *p = '\0';

            fputs(self->outbuf, self->out);
            break;
        }
    }
}
