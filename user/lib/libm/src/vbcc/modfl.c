// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
long double modfl(long double x, long double* iptr)
{
    double ip;
    const double r = modf(x, &ip);

    *iptr = ip;
    return r;
}
