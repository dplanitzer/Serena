// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

// Draw top and bottom edges with '-', left and right edges with '|' and all
// corners with '-';
const ft_rectstyle ft_rectstyle_hflat = {'-', '-', '-', '|', '-', '-', '-', '|'};

// Draw top and bottom edges with '-', left and right edges with '|' and all
// corners with '|';
const ft_rectstyle ft_rectstyle_vflat = {'|', '-', '|', '|', '|', '-', '|', '|'};

// Draw top and bottom edges with '-', left and right edges with '|' and all
// corners with '+';
const ft_rectstyle ft_rectstyle_plus = {'+', '-', '+', '|', '+', '-', '+', '|'};



void ft_ctx_drawrect(ft_ctx_t _Nonnull self, const ft_rectstyle* _Nonnull style, int width, int height)
{
    // A rectangle outline needs at least 2 columns and 2 rows
    if (self->type == _FT_TERM_NONE || width < 2 || height < 2) {
        return;
    }

    // The cursor doesn't move on after we have drawn a character of the right edge if
    // the rectangle touches the last column of the screen
    const int advance = __ft_advance(self, width);
    const int dx = width - 1 + advance;

    putc(style->top_left, self->out);
    ft_ctx_hline(self, style->top, width - 2);
    putc(style->top_right, self->out);

    // Go back and forth between the left and right edges
    for (int y = 0; y < height - 2; y++) {
        if (y & 1) {
            ft_ctx_move(self, -1, 1);
            putc(style->left, self->out);
            ft_ctx_move(self, width - 2, 0);
            putc(style->right, self->out);
        }
        else {
            ft_ctx_move(self, -advance, 1);
            putc(style->right, self->out);
            ft_ctx_move(self, -dx, 0);
            putc(style->left, self->out);
        }
    }

    // The cursor is behind the left edge if the number of rows between the top and
    // bottom edges is odd and behind the right edge otherwise
    ft_ctx_move(self, (height & 1) ? -1 : -dx, 1);

    putc(style->bottom_left, self->out);
    ft_ctx_hline(self, style->bottom, width - 2);
    putc(style->bottom_right, self->out);
}
