// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
long double remquol(long double x, long double y, int* quo)
{
    return remquo(x, y, quo);
}
