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



void ft_drawrect(const ft_rectstyle* _Nonnull style, int width, int height)
{
    // A rectangle outline needs at least 2 columns and 2 rows
    if (__ft_term_type == _FT_TERM_NONE || width < 2 || height < 2) {
        return;
    }

    // The cursor doesn't move on after we have drawn a character of the right edge if
    // the rectangle touches the last column of the screen
    const int advance = __ft_advance(width);
    const int dx = width - 1 + advance;

    putc(style->top_left, termout);
    ft_hline(style->top, width - 2);
    putc(style->top_right, termout);

    // Go back and forth between the left and right edges
    for (int y = 0; y < height - 2; y++) {
        if (y & 1) {
            ft_move(-1, 1);
            putc(style->left, termout);
            ft_move(width - 2, 0);
            putc(style->right, termout);
        }
        else {
            ft_move(-advance, 1);
            putc(style->right, termout);
            ft_move(-dx, 0);
            putc(style->left, termout);
        }
    }

    // The cursor is behind the left edge if the number of rows between the top and
    // bottom edges is odd and behind the right edge otherwise
    ft_move((height & 1) ? -1 : -dx, 1);

    putc(style->bottom_left, termout);
    ft_hline(style->bottom, width - 2);
    putc(style->bottom_right, termout);
}
