// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

void ft_ctx_hline(ft_ctx_t _Nonnull self, unsigned int ch, int count)
{
    if (ch == '\0' || count <= 0) {
        return;
    }

    int count8 = count >> 3;
    int count1 = count & 0x7;

    self->outbuf[0] = (char)ch;
    self->outbuf[1] = (char)ch;
    self->outbuf[2] = (char)ch;
    self->outbuf[3] = (char)ch;
    self->outbuf[4] = (char)ch;
    self->outbuf[5] = (char)ch;
    self->outbuf[6] = (char)ch;
    self->outbuf[7] = (char)ch;

    while (count8-- > 0) {
        fwrite(self->outbuf, 1, 8, self->out);
    }
    if (count1 > 0) {
        fwrite(self->outbuf, 1, count1, self->out);
    }
}
