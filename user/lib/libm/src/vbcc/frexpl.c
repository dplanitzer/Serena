// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
long double frexpl(long double x, int* exp)
{
    return frexp(x, exp);
}
