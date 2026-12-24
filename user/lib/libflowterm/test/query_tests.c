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
