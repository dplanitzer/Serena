// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
long double ldexpl(long double x, int exp)
{
    return scalbn(x, exp);
}
