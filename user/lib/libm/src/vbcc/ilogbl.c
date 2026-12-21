// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
int ilogbl(long double x)
{
    return ilogb(x);
}
