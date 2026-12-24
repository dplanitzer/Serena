// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"


// Returns by how many columns the cursor moves when the last character of a line of
// 'width' characters is printed. The line starts at the current cursor position. This
// is 1, except if the line ends in the last column of the screen. The cursor stays on
// top of the last character in this case.
//
// We have to ask the terminal for the cursor position to find this out. Assumes that
// the line doesn't touch the last column if the terminal isn't able to report it.
int __ft_advance(int width)
{
    const int saved_err = errno;
    int x, y, w, h;
    int r = 1;

    // Don't read the reply from something that isn't a terminal. We would swallow
    // the input of the application.
    if (__ft_hascap(FT_CAP_REPORT) && __ft_isterm(termin) && ft_curpos(&x, &y) == 0) {
        ft_screensize(&w, &h);

        if (x + width - 1 == w) {
            r = 0;
        }
    }
    errno = saved_err;

    return r;
}
