// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
long double nexttowardl(long double x, long double y)
{
    return nextafter(x, y);
}
