// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
long double fmal(long double x, long double y, long double z)
{
    return fma(x, y, z);
}
