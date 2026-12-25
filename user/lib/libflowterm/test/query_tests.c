// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <errno.h>
#include <stdbool.h>


void curpos_test(int argc, char *argv[])
{
    int x, y;

    const int r = ft_curpos(&x, &y);
    printf("r: %d, x: %d, y: %d\n", r, x, y);
}

// Expected: all 1 for TERM=vt100, all 0 for TERM=vt05, all 0 except keypad for TERM=vt52
void caps_test(int argc, char *argv[])
{
    printf("style: %d\n", ft_hascap(FT_CAP_STYLE));
    printf("color: %d\n", ft_hascap(FT_CAP_COLOR));
    printf("cursor: %d\n", ft_hascap(FT_CAP_CURSOR));
    printf("autowrap: %d\n", ft_hascap(FT_CAP_AUTOWRAP));
    printf("save: %d\n", ft_hascap(FT_CAP_SAVE));
    printf("insert mode: %d\n", ft_hascap(FT_CAP_INSERT_MODE));
    printf("keypad: %d\n", ft_hascap(FT_CAP_KEYPAD));
    printf("mouse: %d\n", ft_hascap(FT_CAP_MOUSE));
    printf("report: %d\n", ft_hascap(FT_CAP_REPORT));
    printf("style + color: %d\n", ft_hascap(FT_CAP_STYLE | FT_CAP_COLOR));
}

void screensize_test(int argc, char *argv[])
{
    int w, h;

    ft_screensize(&w, &h);
    printf("w: %d, h: %d\n", w, h);
}

// Expected: 0, 0
void status_test(int argc, char *argv[])
{
    errno = 0;
    printf("status: %d, errno: %d\n", ft_status(), errno);
}
