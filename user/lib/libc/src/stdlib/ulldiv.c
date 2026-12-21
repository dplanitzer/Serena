// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <__crt.h>
#include <_udiv.h>
#include <_uimaxdiv.h>

ulldiv_t ulldiv(unsigned long long x, unsigned long long y)
{
    iu64_t xy[2], q, r;
    ulldiv_t z;

    xy[0].u64 = x;
    xy[1].u64 = y;

    _divmodu64(xy, &q, &r);
    
    z.quot = q.u64;
    z.rem = r.u64;

    return z;
}

uimaxdiv_t uimaxdiv(uintmax_t x, uintmax_t y)
{
    iu64_t xy[2], q, r;
    uimaxdiv_t z;

    xy[0].u64 = x;
    xy[1].u64 = y;

    _divmodu64(xy, &q, &r);
    
    z.quot = q.u64;
    z.rem = r.u64;
    
    return z;
}
