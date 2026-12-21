// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
long double scalblnl(long double x, long n)
{
    return scalbln(x, n);
}
