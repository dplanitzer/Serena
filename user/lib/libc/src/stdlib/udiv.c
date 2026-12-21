// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <_udiv.h>

#if !defined(__M68K__)
udiv_t udiv(unsigned int x, unsigned int y)
{
    const udiv_t r = { x / y, x % y };
    return r;
}

uldiv_t uldiv(unsigned long x, unsigned long y)
{
    const uldiv_t r = { x / y, x % y };
    return r;
}
#endif
