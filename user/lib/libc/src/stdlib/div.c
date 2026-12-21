// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <_absdiv.h>

#if !defined(__M68K__)
div_t div(int x, int y)
{
    const div_t r = { x / y, x % y };
    return r;
}

ldiv_t ldiv(long x, long y)
{
    const ldiv_t r = { x / y, x % y };
    return r;
}
#endif
