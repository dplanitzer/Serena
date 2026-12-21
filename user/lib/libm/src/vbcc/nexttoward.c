// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
double nexttoward(double x, long double y)
{
    return nextafter(x, y);
}
